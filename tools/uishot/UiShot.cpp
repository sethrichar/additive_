// additive_uishot <outDir>: creates the processor + editor, saves ui_<scale>_v<variant>.png for review.
#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"
#include <cstdio>

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: additive_uishot <outDir>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::File out(juce::String(argv[1]).startsWith("/") ? juce::String(argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]).getFullPathName());
    out.createDirectory();
    additive::AdditiveProcessor proc;
    proc.prepareToPlay(48000.0, 512);
    {   // a held C3 so the output scope has something to show
        juce::AudioBuffer<float> buf(2, 512); juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 48, 0.8f), 0);
        for (int i = 0; i < 40; ++i) { buf.clear(); proc.processBlock(buf, midi); midi.clear(); }
    }
    auto* ed = dynamic_cast<additive::AdditiveEditor*>(proc.createEditorIfNeeded());
    if (ed == nullptr) { std::fprintf(stderr, "no editor\n"); return 1; }
    std::printf("controls reachable: %d\n", ed->numControls());
    int written = 0;
    for (int pct : { 100, 200 })
    {
        ed->setSize(additive::ui::theme::kDesignW * pct / 100, additive::ui::theme::kDesignH * pct / 100);
        for (int v = 0; v < (pct == 100 ? 4 : 1); ++v)
        {
            ed->showVariant(v);
            ed->prepareForSnapshot();
            auto img = ed->createComponentSnapshot(ed->getLocalBounds(), false, 1.0f);
            auto f = out.getChildFile("ui_" + juce::String(pct) + "_v" + juce::String(v) + ".png");
            f.deleteFile();
            juce::FileOutputStream os(f);
            if (os.openedOk() && juce::PNGImageFormat().writeImageToStream(img, os)) { ++written; std::printf("wrote %s (%d x %d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight()); }
        }
    }
    proc.editorBeingDeleted(ed);
    delete ed;
    return written == 5 ? 0 : 1;
}
