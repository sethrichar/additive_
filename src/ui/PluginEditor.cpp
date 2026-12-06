#include "ui/PluginEditor.h"
#include <cmath>

namespace additive {

using namespace ui;
using dsp::P;

namespace {
constexpr int kMargin = 6, kGap = 6;
constexpr int kColW[5] = { 300, 420, 196, 232, 216 };   // Osc/Mixer, Matrix, Filters, Chord Drive/FX, Master (sums to 1400 - 6 gaps)
constexpr int kMainY = PresetBar::kHeight + kMargin + kGap, kMainH = 520;
constexpr int kBottomY = kMainY + kMainH + kGap, kBottomH = theme::kDesignH - kBottomY - kMargin;
}

AdditiveEditor::AdditiveEditor(AdditiveProcessor& p)
    : AudioProcessorEditor(&p), processor_(p), tooltips_(nullptr, 700),
      presetBar_(p),
      osc_(p.apvts(), "Oscillators / Mixer"), matrix_(p.apvts(), "Distortion Matrix"), filters_(p.apvts(), "Filters"),
      fx_(p.apvts(), "Chord Drive / FX"), master_(p.apvts(), "Master"),
      bottom_(juce::TabbedButtonBar::TabsAtTop), modMatrix_(p.apvts())
{
    setLookAndFeel(&laf_);
    content_.setSize(theme::kDesignW, theme::kDesignH);
    addAndMakeVisible(content_);
    content_.addAndMakeVisible(presetBar_);
    for (auto* pn : { &osc_, &matrix_, &filters_, &fx_, &master_ }) content_.addAndMakeVisible(*pn);
    buildOsc(); buildMatrix(); buildFilters(); buildFx(); buildMaster(); buildBottom();

    setResizable(true, true);
    setResizeLimits(int(theme::kDesignW * theme::kMinScale), int(theme::kDesignH * theme::kMinScale), int(theme::kDesignW * theme::kMaxScale), int(theme::kDesignH * theme::kMaxScale));
    getConstrainer()->setFixedAspectRatio(double(theme::kDesignW) / double(theme::kDesignH));
    const float scale = juce::jlimit(theme::kMinScale, theme::kMaxScale, float(processor_.apvts().state.getProperty("uiScale", 1.0f)));
    setSize(int(std::lround(theme::kDesignW * scale)), int(std::lround(theme::kDesignH * scale)));
}

AdditiveEditor::~AdditiveEditor()
{
    setLookAndFeel(nullptr);
}

void AdditiveEditor::buildOsc()
{
    auto& a = processor_.apvts();
    osc_.heading("Voice", 44);
    osc_.choice(P::voice_mode, "Mode", 76); osc_.choice(P::glide_mode, "Glide", 76); osc_.toggle(P::mono_retrigger, "Retrig", 64);
    osc_.newRow();
    osc_.knob(P::glide_time, "Glide"); osc_.knob(P::bend_range, "Bend"); osc_.knob(P::transpose, "Transpose");
    osc_.newRow();
    auto tabs = std::make_unique<SubTabs>(a); oscTabs_ = tabs.get();
    for (int o = 0; o < 2; ++o)
    {
        auto& pg = tabs->page(o == 0 ? "Osc 1" : "Osc 2");
        const P on = o == 0 ? P::osc1_on : P::osc2_on, shape = o == 0 ? P::osc1_shape : P::osc2_shape, coarse = o == 0 ? P::osc1_coarse : P::osc2_coarse;
        const P fine = o == 0 ? P::osc1_fine : P::osc2_fine, reset = o == 0 ? P::osc1_reset : P::osc2_reset, level = o == 0 ? P::osc1_level : P::osc2_level;
        pg.toggle(on, "On", 56); pg.toggle(reset, "Phase Reset", 100); pg.newRow();
        pg.custom(std::make_unique<WavePreview>(a, shape), 0, 64, true);     // the cycle Shape currently selects
        pg.knob(shape, "Shape"); pg.knob(coarse, "Coarse"); pg.knob(fine, "Fine"); pg.knob(level, "Level");
    }
    { auto& pg = tabs->page("Sub/Noise");
      pg.heading("Sub"); pg.custom(std::make_unique<WavePreview>(a, P::sub_shape, true), 0, 48, true);
      pg.choice(P::sub_octave, "Octave", 70); pg.knob(P::sub_shape, "Shape"); pg.knob(P::sub_level, "Level"); pg.newRow();
      pg.heading("Noise"); pg.choice(P::noise_type, "Type", 70); pg.knob(P::noise_level, "Level"); }
    { auto& pg = tabs->page("Ext/FB");
      pg.heading("External In"); pg.choice(P::ext_mode, "Mode", 90); pg.knob(P::ext_level, "Level"); pg.newRow();
      pg.heading("Feedback"); pg.knob(P::fb_amount, "Amount"); pg.knob(P::fb_tone, "Tone"); pg.choice(P::fb_tap, "Tap", 110); pg.toggle(P::fb_invert, "Invert", 64); }
    osc_.custom(std::move(tabs), 0, 330, true);
}

void AdditiveEditor::buildMatrix()
{
    auto& a = processor_.apvts();
    auto hd = std::make_unique<HarmonicDisplay>([this](dsp::ParamValues& v) { processor_.readParams(v); });
    harmonics_ = hd.get();
    matrix_.custom(std::move(hd), 0, 104, true);
    matrix_.choice(P::mx_routing, "Routing", 86); matrix_.choice(P::mx_oversample, "Oversampling", 86); matrix_.toggle(P::mx_autogain, "Auto-Gain", 86);
    matrix_.newRow();
    matrix_.knob(P::mx_in_trim, "Input"); matrix_.knob(P::mx_out_trim, "Output"); matrix_.knob(P::mx_dry, "Dry"); matrix_.knob(P::mx_balance, "Balance");
    matrix_.newRow();
    auto tabs = std::make_unique<SubTabs>(a); slotTabs_ = tabs.get();
    for (int s = 0; s < 4; ++s)
    {
        auto& pg = tabs->page("Slot " + juce::String(s + 1));
        auto sp = [s](P base) { return dsp::offsetParam(base, s, dsp::kSlotStride); };
        pg.choice(sp(P::mx1_type), "Type", 140); pg.toggle(sp(P::mx1_bypass), "Bypass", 70); pg.newRow();
        pg.knob(sp(P::mx1_drive), "Drive"); pg.knob(sp(P::mx1_bias), "Bias"); pg.knob(sp(P::mx1_tone), "Tone"); pg.knob(sp(P::mx1_mix), "Mix"); pg.knob(sp(P::mx1_output), "Output"); pg.newRow();
        for (int h = 2; h <= 8; ++h) pg.knob(dsp::P(uint16_t(sp(P::mx1_h2)) + uint16_t(h - 2)), "H" + juce::String(h), true);
    }
    matrix_.custom(std::move(tabs), 0, 262, true);
}

void AdditiveEditor::buildFilters()
{
    auto& a = processor_.apvts();
    auto tabs = std::make_unique<SubTabs>(a); filterTabs_ = tabs.get();
    for (int f = 0; f < 2; ++f)
    {
        auto& pg = tabs->page(f == 0 ? "Filter 1" : "Filter 2");
        pg.choice(f == 0 ? P::f1_mode : P::f2_mode, "Mode", 80); pg.knob(f == 0 ? P::f1_keytrack : P::f2_keytrack, "Key Track"); pg.newRow();
        pg.knob(f == 0 ? P::f1_cutoff : P::f2_cutoff, "Cutoff"); pg.knob(f == 0 ? P::f1_res : P::f2_res, "Resonance"); pg.newRow();
        pg.knob(f == 0 ? P::f1_drive : P::f2_drive, "Drive");
        if (f == 1) pg.knob(P::flt_offset, "Offset");
    }
    filters_.custom(std::move(tabs), 0, 262, true);
    filters_.heading("Routing");
    filters_.choice(P::flt_routing, "Order", 96); filters_.toggle(P::flt_married, "Married", 70); filters_.newRow();
    filters_.knob(P::flt_balance, "Balance"); filters_.knob(P::env3_amount, "Env Amount");
}

void AdditiveEditor::buildFx()
{
    auto& a = processor_.apvts();
    auto tabs = std::make_unique<SubTabs>(a); fxTabs_ = tabs.get();
    { auto& pg = tabs->page("Drive");
      pg.choice(P::cd_type, "Type", 110); pg.toggle(P::cd_bypass, "Bypass", 70); pg.newRow();
      pg.knob(P::cd_drive, "Drive"); pg.knob(P::cd_tone, "Tone"); pg.knob(P::cd_mix, "Mix"); pg.newRow(); pg.knob(P::cd_output, "Output"); }
    { auto& pg = tabs->page("Chorus");
      pg.choice(P::ch_mode, "Mode", 80); pg.toggle(P::ch_bypass, "Bypass", 70); pg.newRow();
      pg.knob(P::ch_mix, "Mix"); pg.toggle(P::ch_hiss, "Hiss", 60); }
    { auto& pg = tabs->page("Delay");
      pg.choice(P::dl_mode, "Mode", 80); pg.toggle(P::dl_bypass, "Bypass", 70); pg.newRow();
      pg.toggle(P::dl_sync, "Sync", 56); pg.choice(P::dl_div, "Division", 90); pg.newRow();
      pg.knob(P::dl_time, "Time"); pg.knob(P::dl_feedback, "Feedback"); pg.knob(P::dl_tone, "Tone"); pg.newRow();
      pg.knob(P::dl_wow, "Wow/Flutter"); pg.knob(P::dl_mix, "Mix"); pg.toggle(P::dl_pingpong, "Ping-Pong", 80); }
    { auto& pg = tabs->page("Reverb");
      pg.choice(P::rv_mode, "Mode", 80); pg.toggle(P::rv_bypass, "Bypass", 70); pg.newRow();
      pg.knob(P::rv_size, "Size"); pg.knob(P::rv_decay, "Decay"); pg.knob(P::rv_predelay, "Pre-Delay"); pg.newRow();
      pg.knob(P::rv_damping, "Damping"); pg.knob(P::rv_tension, "Tension"); pg.knob(P::rv_drip, "Drip"); pg.newRow(); pg.knob(P::rv_mix, "Mix"); }
    fx_.custom(std::move(tabs), 0, 330, true);
}

void AdditiveEditor::buildMaster()
{
    auto& a = processor_.apvts();
    master_.knob(P::width, "Width"); master_.knob(P::output_gain, "Output"); master_.newRow();
    auto tabs = std::make_unique<SubTabs>(a); masterTabs_ = tabs.get();
    { auto& pg = tabs->page("Squash");
      // Everyday controls first; crossovers, band gains and trims sit behind "More" (every parameter stays reachable).
      pg.choice(P::sq_position, "Position", 96);
      auto more = std::make_unique<juce::TextButton>("More");
      more->setClickingTogglesState(true); more->setTooltip("Show crossovers, band gains and input/output trims");
      auto* moreBtn = more.get(); auto* page = &pg;
      pg.custom(std::move(more), 52, 22); pg.newRow();
      pg.knob(P::sq_depth, "Depth", true); pg.knob(P::sq_time, "Time", true); pg.knob(P::sq_up, "Upward", true); pg.knob(P::sq_down, "Downward", true);
      const int advanced = pg.mark();
      pg.knob(P::sq_low_x, "Low X", true); pg.knob(P::sq_high_x, "High X", true); pg.knob(P::sq_in, "Input", true); pg.knob(P::sq_out, "Output", true);
      pg.knob(P::sq_gain_lo, "Low", true); pg.knob(P::sq_gain_mid, "Mid", true); pg.knob(P::sq_gain_hi, "High", true);
      pg.setHiddenFrom(advanced, true);
      moreBtn->onClick = [page, moreBtn, advanced] { page->setHiddenFrom(advanced, !moreBtn->getToggleState()); };
      squashMore_ = moreBtn; }
    { auto& pg = tabs->page("Console");
      pg.toggle(P::con_bypass, "Bypass", 70); pg.newRow();
      pg.knob(P::con_input, "Input", true); pg.knob(P::con_low_gain, "Low", true); pg.knob(P::con_mid_gain, "Mid", true); pg.newRow();
      pg.knob(P::con_high_gain, "High", true); pg.knob(P::con_output, "Output", true); pg.newRow();
      pg.choice(P::con_hpf, "HPF", 56); pg.choice(P::con_low_freq, "Low Hz", 56); pg.choice(P::con_mid_freq, "Mid Hz", 56); }
    master_.custom(std::move(tabs), 0, 322, true);
    master_.newRow();
    master_.custom(std::make_unique<Scope>(processor_.scope()), 0, 78, true);   // output waveform
}

void AdditiveEditor::buildBottom()
{
    auto& a = processor_.apvts();
    bottom_.setTabBarDepth(26); bottom_.setOutline(0);
    // Envelopes: 3 x 2 grid
    const char* envNames[6] = { "Drive Env", "Amp Env", "Filter Env", "Env 4", "Env 5", "Env 6" };
    const P envBase[6] = { P::env1_attack, P::env2_attack, P::env3_attack, P::env4_attack, P::env5_attack, P::env6_attack };
    for (int e = 0; e < 6; ++e)
    {
        auto pn = std::make_unique<Panel>(a, envNames[e]);
        const auto b = uint16_t(envBase[e]);
        // Faders (not knobs): ADSR reads better as a row of levels. Height = the grid cell minus title and padding.
        const int faderH = (kBottomH - 26 - 8 - kGap) / 2 - Panel::kTitleH - 2 * Panel::kPad;
        const char* lbl[6] = { "Attack", "Decay", "Sustain", "Release", "Curve", "Vel" };
        for (int k = 0; k < 6; ++k) pn->slider(P(b + uint16_t(k)), lbl[k], faderH);
        if (e == 0) pn->slider(P::env1_depth, "Depth", faderH);
        if (e == 2) pn->slider(P::env3_amount, "Amount", faderH);
        envPage_.addAndMakeVisible(*pn);
        envPanels_.push_back(std::move(pn));
    }
    for (int l = 0; l < 3; ++l)
    {
        auto pn = std::make_unique<Panel>(a, "LFO " + juce::String(l + 1));
        auto lp = [l](int off) { return P(uint16_t(dsp::offsetParam(P::lfo1_shape, l, dsp::kLfoStride)) + uint16_t(off)); };
        pn->choice(lp(0), "Shape", 120); pn->knob(lp(1), "Rate"); pn->toggle(lp(2), "Sync", 56); pn->choice(lp(3), "Division", 84); pn->newRow();
        pn->knob(lp(6), "Phase"); pn->knob(lp(7), "Fade In"); pn->toggle(lp(4), "Poly", 56); pn->toggle(lp(5), "Retrigger", 84); pn->toggle(lp(8), "Bipolar", 70);
        lfoPage_.addAndMakeVisible(*pn);
        lfoPanels_.push_back(std::move(pn));
    }
    bottom_.addTab("Envelopes", theme::bg, &envPage_, false);
    bottom_.addTab("LFOs", theme::bg, &lfoPage_, false);
    macros_ = std::make_unique<Panel>(a, "Macros");
    for (int m = 0; m < 4; ++m) macros_->knob(P(uint16_t(P::macro1) + uint16_t(m)), "Macro " + juce::String(m + 1));
    modPage_.addAndMakeVisible(modMatrix_); modPage_.addAndMakeVisible(*macros_);
    bottom_.addTab("Mod Matrix", theme::bg, &modPage_, false);
    content_.addAndMakeVisible(bottom_);
}

void AdditiveEditor::resized()
{
    const float scale = float(getWidth()) / float(theme::kDesignW);
    content_.setTransform(juce::AffineTransform::scale(scale));
    content_.setBounds(0, 0, theme::kDesignW, theme::kDesignH);
    processor_.apvts().state.setProperty("uiScale", scale, nullptr);

    presetBar_.setBounds(kMargin, kMargin, theme::kDesignW - 2 * kMargin, PresetBar::kHeight);
    int x = kMargin;
    Panel* cols[5] = { &osc_, &matrix_, &filters_, &fx_, &master_ };
    for (int i = 0; i < 5; ++i) { cols[i]->setBounds(x, kMainY, kColW[i], kMainH); x += kColW[i] + kGap; }
    bottom_.setBounds(kMargin, kBottomY, theme::kDesignW - 2 * kMargin, kBottomH);

    // Bottom pages lay out their panels in grids.
    auto page = bottom_.getLocalBounds().withTrimmedTop(bottom_.getTabBarDepth()).reduced(0, 4);
    const int pw = (page.getWidth() - 2 * kGap) / 3;
    for (size_t e = 0; e < envPanels_.size(); ++e)
    {
        const int c = int(e) % 3, r = int(e) / 3; const int ph = (page.getHeight() - kGap) / 2;
        envPanels_[e]->setBounds(c * (pw + kGap), r * (ph + kGap), pw, ph);
    }
    for (size_t l = 0; l < lfoPanels_.size(); ++l) lfoPanels_[l]->setBounds(int(l) * (pw + kGap), 0, pw, page.getHeight());
    const int macroW = 4 * (Knob::kWidth + 6) + 2 * Panel::kPad + 6;
    macros_->setBounds(page.getWidth() - macroW, 0, macroW, Panel::kTitleH + 2 * Panel::kPad + Knob::kHeight);
    modMatrix_.setBounds(0, 0, page.getWidth() - macroW - kGap, page.getHeight());
}

void AdditiveEditor::paint(juce::Graphics& g) { g.fillAll(theme::bg); }

void AdditiveEditor::showVariant(int v)
{
    bottom_.setCurrentTabIndex(v % 3);
    for (auto* t : { oscTabs_, slotTabs_, filterTabs_, fxTabs_ })
        if (t != nullptr) t->setCurrentTabIndex(juce::jmin(v, t->getNumTabs() - 1));
    // Master: variant 3 shows the Squash page with "More" expanded, variant 1 the Console.
    if (masterTabs_ != nullptr) masterTabs_->setCurrentTabIndex(v == 1 ? 1 : 0);
    // setToggleState + onClick instead of triggerClick(): the latter is delivered asynchronously,
    // so a snapshot taken right after showVariant would miss it.
    if (squashMore_ != nullptr) { squashMore_->setToggleState(v == 3, juce::dontSendNotification); if (squashMore_->onClick) squashMore_->onClick(); }
}

void AdditiveEditor::prepareForSnapshot() { if (harmonics_ != nullptr) harmonics_->renderNow(); }

std::vector<juce::String> AdditiveEditor::attachedParameterIds() const
{
    std::vector<juce::String> ids;
    auto add = [&](const std::vector<juce::String>& v) { ids.insert(ids.end(), v.begin(), v.end()); };
    for (const Panel* pn : { &osc_, &matrix_, &filters_, &fx_, &master_ }) add(pn->parameterIds());
    for (const SubTabs* t : { oscTabs_, slotTabs_, filterTabs_, fxTabs_, masterTabs_ }) if (t != nullptr) for (const Panel* pg : t->pages()) add(pg->parameterIds());
    for (const auto& pn : envPanels_) add(pn->parameterIds());
    for (const auto& pn : lfoPanels_) add(pn->parameterIds());
    add(modMatrix_.parameterIds());
    if (macros_) add(macros_->parameterIds());
    return ids;
}

int AdditiveEditor::numControls() const { return int(attachedParameterIds().size()); }

} // namespace additive
