// additive_render — offline renderer for tests and listening packs.
//
//   additive_render --out x.wav [--json x.json] [--sr 48000] [--block 512] [--dur 2.0]
//                   [--note N:startSec:lenSec[:vel]]... [--midi file.mid]
//                   [--param id=value]... [--preset path.xml|preset.json]
//                   [--analyze-from sec] [--analyze-len sec] [--f0 hz] [--harmonics 32]
//                   [--var-blocks seed]   (randomised block sizes, for block-size invariance tests)
//                   [--sweep id:from:to:startSec:endSec]   (linear parameter automation, per block)
//                   [--ext-sine Hz:level]                 (feed a sine into the sidechain bus, for External In)
//                   [--bpm X]                             (host transport: playing at X bpm from ppq 0, for tempo sync)
//
// Exit code 0 on success. Non-finite output exits 2 (and is reported in JSON).

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "plugin/PluginProcessor.h"
#include "analysis/Analysis.h"
#include <iostream>
#include <fstream>
#include <random>

struct NoteSpec { int note; double start, len; float vel; };
struct SweepSpec { juce::String id; float from, to; double start, end; };

// Minimal playhead: playing from ppq 0 at a fixed tempo (tempo-sync tests).
struct RenderPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo pos; pos.setIsPlaying(true); pos.setBpm(bpm); pos.setPpqPosition(ppq); pos.setTimeInSamples(juce::int64(0));
        return pos;
    }
};

static juce::File resolve(const juce::String& path)
{
    return juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File::getCurrentWorkingDirectory().getChildFile(path);
}

static void usage()
{
    std::cerr << "additive_render --out file.wav [--json out.json] [--sr Hz] [--block N] [--dur s]\n"
                 "  [--note N:start:len[:vel]]... [--midi file.mid] [--param id=value]... [--preset file.xml|preset.json]\n"
                 "  [--analyze-from s] [--analyze-len s] [--f0 Hz] [--harmonics N] [--var-blocks seed] [--sweep id:from:to:t0:t1] [--ext-sine Hz:level] [--bpm X]\n";
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    juce::String outPath, jsonPath, midiPath, presetPath;
    double sr = 48000.0, dur = 2.0, analyzeFrom = -1.0, analyzeLen = -1.0, f0 = 0.0;
    int block = 512, numHarm = 32; unsigned varSeed = 0; bool varBlocks = false;
    double extHz = 0.0; float extLevel = 0.5f; double bpm = 0.0;
    std::vector<NoteSpec> notes;
    std::vector<std::pair<juce::String, float>> params;
    std::vector<SweepSpec> sweeps;

    for (int i = 1; i < argc; ++i)
    {
        juce::String a(argv[i]);
        auto next = [&]() -> juce::String { return i + 1 < argc ? juce::String(argv[++i]) : juce::String(); };
        if (a == "--out") outPath = next();
        else if (a == "--json") jsonPath = next();
        else if (a == "--midi") midiPath = next();
        else if (a == "--preset") presetPath = next();
        else if (a == "--sr") sr = next().getDoubleValue();
        else if (a == "--block") block = next().getIntValue();
        else if (a == "--dur") dur = next().getDoubleValue();
        else if (a == "--analyze-from") analyzeFrom = next().getDoubleValue();
        else if (a == "--analyze-len") analyzeLen = next().getDoubleValue();
        else if (a == "--f0") f0 = next().getDoubleValue();
        else if (a == "--harmonics") numHarm = next().getIntValue();
        else if (a == "--var-blocks") { varBlocks = true; varSeed = unsigned(next().getIntValue()); }
        else if (a == "--bpm") bpm = next().getDoubleValue();
        else if (a == "--ext-sine") { auto t = juce::StringArray::fromTokens(next(), ":", ""); if (t.size() < 2) { usage(); return 1; } extHz = t[0].getDoubleValue(); extLevel = t[1].getFloatValue(); }
        else if (a == "--note")
        {
            auto t = juce::StringArray::fromTokens(next(), ":", "");
            if (t.size() < 3) { usage(); return 1; }
            notes.push_back({ t[0].getIntValue(), t[1].getDoubleValue(), t[2].getDoubleValue(), t.size() > 3 ? t[3].getFloatValue() : 0.8f });
        }
        else if (a == "--sweep")
        {
            auto t = juce::StringArray::fromTokens(next(), ":", "");
            if (t.size() < 5) { usage(); return 1; }
            sweeps.push_back({ t[0], t[1].getFloatValue(), t[2].getFloatValue(), t[3].getDoubleValue(), t[4].getDoubleValue() });
        }
        else if (a == "--param")
        {
            auto kv = next();
            const int eq = kv.indexOfChar('=');
            if (eq < 0) { usage(); return 1; }
            params.emplace_back(kv.substring(0, eq), kv.substring(eq + 1).getFloatValue());
        }
        else { usage(); return 1; }
    }
    if (outPath.isEmpty()) { usage(); return 1; }

    additive::AdditiveProcessor proc;
    proc.setPlayConfigDetails(0, 2, sr, block);
    proc.setRateAndBufferSizeDetails(sr, block);
    if (extHz > 0.0) proc.getBus(true, 0)->enable();   // sidechain shares the block buffer's channels with the output

    if (presetPath.isNotEmpty())
    {
        juce::File f = resolve(presetPath);
        if (f.hasFileExtension("json"))
        {
            if (!proc.presets().loadJsonFile(f)) { std::cerr << "Could not parse preset " << presetPath << "\n"; return 1; }
        }
        else if (auto xml = juce::XmlDocument::parse(f))
        {
            juce::MemoryBlock mb; proc.copyXmlToBinary(*xml, mb);
            proc.setStateInformation(mb.getData(), int(mb.getSize()));
        }
        else { std::cerr << "Could not parse preset " << presetPath << "\n"; return 1; }
    }
    for (auto& [id, v] : params)
    {
        if (auto* p = proc.apvts().getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(v));
        else { std::cerr << "Unknown parameter: " << id << "\n"; return 1; }
    }

    // Build the MIDI sequence.
    juce::MidiMessageSequence seq;
    for (auto& n : notes)
    {
        seq.addEvent(juce::MidiMessage::noteOn(1, n.note, n.vel), n.start * sr);
        seq.addEvent(juce::MidiMessage::noteOff(1, n.note), (n.start + n.len) * sr);
    }
    if (midiPath.isNotEmpty())
    {
        juce::File f = resolve(midiPath);
        juce::FileInputStream in(f);
        juce::MidiFile mf;
        if (!in.openedOk() || !mf.readFrom(in)) { std::cerr << "Could not read MIDI " << midiPath << "\n"; return 1; }
        mf.convertTimestampTicksToSeconds();
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (int e = 0; e < mf.getTrack(t)->getNumEvents(); ++e)
            {
                auto m = mf.getTrack(t)->getEventPointer(e)->message;
                if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isAftertouch() || m.isChannelPressure())
                    seq.addEvent(m, m.getTimeStamp() * sr);
            }
    }
    seq.sort();
    seq.updateMatchedPairs();

    const int totalSamples = int(dur * sr + 0.5);
    juce::AudioBuffer<float> out(2, totalSamples);
    out.clear();

    RenderPlayHead playHead; playHead.bpm = bpm;
    if (bpm > 0.0) proc.setPlayHead(&playHead);
    proc.prepareToPlay(sr, block);
    std::mt19937 rng(varSeed);
    int pos = 0, evIdx = 0; bool nonFinite = false;
    juce::AudioBuffer<float> blockBuf(2, block);
    juce::MidiBuffer midi;
    while (pos < totalSamples)
    {
        int n = varBlocks ? int(1 + rng() % unsigned(block)) : block;
        n = std::min(n, totalSamples - pos);
        midi.clear();
        while (evIdx < seq.getNumEvents() && seq.getEventTime(evIdx) < double(pos + n))
        {
            const int off = juce::jlimit(0, n - 1, int(seq.getEventTime(evIdx)) - pos);
            midi.addEvent(seq.getEventPointer(evIdx)->message, off);
            ++evIdx;
        }
        for (auto& sw : sweeps)
        {
            const double t = double(pos) / sr;
            const double u = sw.end > sw.start ? juce::jlimit(0.0, 1.0, (t - sw.start) / (sw.end - sw.start)) : 1.0;
            if (auto* p = proc.apvts().getParameter(sw.id))
                p->setValueNotifyingHost(p->convertTo0to1(float(sw.from + (sw.to - sw.from) * u)));
        }
        juce::AudioBuffer<float> sub(blockBuf.getArrayOfWritePointers(), 2, 0, n);
        sub.clear();
        if (extHz > 0.0)
            for (int i = 0; i < n; ++i)
            {
                const float v = extLevel * float(std::sin(2.0 * juce::MathConstants<double>::pi * extHz * double(pos + i) / sr));
                sub.setSample(0, i, v); sub.setSample(1, i, v);
            }
        playHead.ppq = double(pos) / sr * bpm / 60.0;
        proc.processBlock(sub, midi);
        for (int ch = 0; ch < 2; ++ch)
        {
            out.copyFrom(ch, pos, sub, ch, 0, n);
            for (int i = 0; i < n; ++i) if (!std::isfinite(sub.getSample(ch, i))) nonFinite = true;
        }
        pos += n;
    }
    proc.releaseResources();
    proc.setPlayHead(nullptr);

    // Write WAV (24-bit).
    {
        juce::File f = resolve(outPath);
        f.getParentDirectory().createDirectory();
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os(f.createOutputStream());
        if (!os) { std::cerr << "Cannot write " << outPath << "\n"; return 1; }
        auto w = wav.createWriterFor(os, juce::AudioFormatWriterOptions().withSampleRate(sr).withNumChannels(2).withBitsPerSample(24));
        if (!w) { std::cerr << "Cannot create WAV writer\n"; return 1; }
        juce::AudioBuffer<float> clipped(out);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < totalSamples; ++i)
                clipped.setSample(ch, i, std::isfinite(clipped.getSample(ch, i)) ? juce::jlimit(-1.0f, 1.0f, clipped.getSample(ch, i)) : 0.0f);
        w->writeFromAudioSampleBuffer(clipped, 0, totalSamples);
    }

    // Analysis on the left channel (mono sum would hide width tests; L is the reference).
    {
        using namespace additive::analysis;
        const int from = analyzeFrom >= 0 ? int(analyzeFrom * sr) : 0;
        const int len  = analyzeLen  >= 0 ? int(analyzeLen * sr)  : totalSamples - from;
        const int n = juce::jlimit(0, totalSamples - from, len);
        const float* x = out.getReadPointer(0) + from;
        Stats st = stats(x, size_t(n));
        st.hasNaN = st.hasNaN || nonFinite;
        Spectrum spec = spectrum(x, size_t(n), sr);
        std::unique_ptr<Harmonics> h;
        double fund = f0;
        if (fund <= 0.0 && !notes.empty()) fund = 440.0 * std::pow(2.0, (notes[0].note - 69) / 12.0);
        if (fund > 0.0 && n > 0) h = std::make_unique<Harmonics>(harmonics(spec, fund, numHarm));
        const auto json = toJson(st, n > 0 ? &spec : nullptr, h.get());
        if (jsonPath.isNotEmpty())
        {
            juce::File jf = resolve(jsonPath); jf.getParentDirectory().createDirectory();
            jf.replaceWithText(json);
        }
        std::cout << json;
    }
    return nonFinite ? 2 : 0;
}
