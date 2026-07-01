/*
    ==============================================================================
    TEAL Channel Strip — PluginEditor.cpp
    ==============================================================================
*/

#include "PluginEditor.h"

namespace teal
{

using namespace theme;
namespace P = teal::pid;

//==============================================================================
TealAudioProcessorEditor::TealAudioProcessorEditor (TealAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (content);
    content.onResized = [this] { layoutContent(); };

    buildSections();
    buildToolbar();

    analyser = std::make_unique<SpectrumAnalyzer> (processor);
    eqCurve  = std::make_unique<EqCurve> (processor);
    content.addAndMakeVisible (*analyser);
    content.addAndMakeVisible (*eqCurve);

    for (auto* m : { &meterL, &meterR }) content.addAndMakeVisible (*m);
    for (auto* g : { &grGate, &grComp, &grLim }) content.addAndMakeVisible (*g);
    content.addAndMakeVisible (overloadLed);
    for (auto* l : { &ppmLabel, &vuLabel, &meterCaption })
    {
        l->setColour (juce::Label::textColourId, col::textMuted);
        l->setFont (juce::Font (10.0f, juce::Font::bold));
        l->setJustificationType (juce::Justification::centred);
        content.addAndMakeVisible (*l);
    }
    meterCaption.setText ("L  R   dBFS", juce::dontSendNotification);

    setResizable (false, false);
    setZoom (1.0f);
    startTimerHz (30);
}

TealAudioProcessorEditor::~TealAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void TealAudioProcessorEditor::buildSections()
{
    auto& s = processor.getApvts();
    auto make = [&] (std::unique_ptr<SectionComponent>& sec, const juce::String& title)
    {
        sec = std::make_unique<SectionComponent> (title, s);
        content.addAndMakeVisible (*sec);
    };

    auto bindLed = [&] (SectionComponent& sec, const char* id, juce::Colour c = col::ledGreen)
    {
        ledBindings.push_back ({ &sec.addLed (c), id });
    };

    // ---- Filters -----------------------------------------------------------
    make (filters, "Filters");
    filters->addToggle (P::filterHpfOn, "HPF");
    filters->addToggle (P::filterLpfOn, "LPF");
    bindLed (*filters, P::filterHpfOn);
    filters->addBreak();
    filters->addKnob (P::filterHpfHz, "HPF", KnobStyle::Teal);
    filters->addKnob (P::filterLpfHz, "LPF", KnobStyle::Teal);
    filters->addBreak();
    filters->addButton (P::filterHpfX3, "x3");
    filters->addButton (P::filterLpfDiv3, juce::String::fromUTF8 ("\xc3\xb7""3"));
    filters->addBreak();
    filters->addCombo (P::filterRouting, choices::filterRouting(), {});

    // ---- Gate / Expander ---------------------------------------------------
    make (gate, "Gate / Expander");
    gate->addToggle (P::gateOn, "GATE");
    bindLed (*gate, P::gateOn);
    gate->addCombo (P::gateMode, choices::gateMode(), {});
    gate->addToggle (P::gateInvert, "INV");
    gate->addBreak();
    gate->addKnob (P::gateThreshold, "THRESH");
    gate->addKnob (P::gateRange, "RANGE");
    gate->addKnob (P::gateRelease, "RELEASE");
    gate->addBreak();
    gate->addKnob (P::gateRatio, "RATIO");
    gate->addKnob (P::gateHold, "HOLD");
    gate->addBreak();
    gate->addButton (P::gateThreshShift, "-30");
    gate->addButton (P::gateReleaseLin, "LINEAR");
    gate->addButton (P::gateKeyListen, "KEY");
    gate->addCombo (P::gateAttack, choices::gateAttack(), {});
    gate->addBreak();
    gate->addKnob (P::gateScHpfHz, "SC-HPF");
    gate->addKnob (P::gateScLpfHz, "SC-LPF");
    gate->addButton (P::gateScHpfHiQ, "HPF Q");
    gate->addButton (P::gateScLpfHiQ, "LPF Q");

    // ---- Compressor --------------------------------------------------------
    make (compressor, "Compressor");
    compressor->addToggle (P::compOn, "COMP");
    bindLed (*compressor, P::compOn);
    compressor->addButton (P::compHardKnee, "H.KNEE");
    compressor->addButton (P::compAutoRel, "AUTO");
    compressor->addButton (P::compAmbience, "AMBNC");
    compressor->addBreak();
    compressor->addKnob (P::compThreshold, "THRESH");
    compressor->addKnob (P::compRatio, "RATIO");
    compressor->addKnob (P::compAttack, "ATTACK");
    compressor->addKnob (P::compRelease, "RELEASE");
    compressor->addBreak();
    compressor->addKnob (P::compMakeup, "MAKEUP", KnobStyle::Red);
    compressor->addKnob (P::compMix, "MIX", KnobStyle::Teal);
    compressor->addKnob (P::compScHpfHz, "SC-HP");
    compressor->addBreak();
    compressor->addButton (P::dynExtKey, "EXT KEY");
    compressor->addButton (P::dynLink, "SC LINK");

    // ---- Limiter -----------------------------------------------------------
    make (limiter, "Limiter");
    limiter->addToggle (P::limOn, "LIM");
    bindLed (*limiter, P::limOn);
    limiter->addBreak();
    limiter->addKnob (P::limThreshold, "THRESH");
    limiter->addKnob (P::limRelease, "RELEASE");
    limiter->addBreak();
    limiter->addKnob (P::limMakeup, "MAKEUP", KnobStyle::Red);
    limiter->addKnob (P::limMix, "MIX", KnobStyle::Teal);
    limiter->addBreak();
    limiter->addButton (P::limFastAtk, "FAST");
    limiter->addButton (P::limClip, "CLIP");

    // ---- Equalizer ---------------------------------------------------------
    make (eq, "Equalizer");
    eq->addToggle (P::eqOn, "EQ IN");
    bindLed (*eq, P::eqOn);
    eq->addButton (P::eqAutoListen, "AUTO LISTEN");
    eq->addCombo (P::eqRouting, choices::eqRouting(), {});
    eq->addBreak();
    // HF
    eq->addToggle (P::eqHfOn, "HF");
    eq->addKnob (P::eqHfGain, "GAIN");
    eq->addKnob (P::eqHfHz, "FREQ", KnobStyle::Teal);
    eq->addButton (P::eqHfPeak, "PEAK");
    eq->addButton (P::eqHfSheen, "SHEEN");
    eq->addBreak();
    // HMF
    eq->addToggle (P::eqHmfOn, "HMF");
    eq->addKnob (P::eqHmfGain, "GAIN");
    eq->addKnob (P::eqHmfHz, "FREQ", KnobStyle::Teal);
    eq->addKnob (P::eqHmfQ, "Q");
    eq->addButton (P::eqHmfNotch, "NOTCH");
    eq->addButton (P::eqHmfX2, "x2");
    eq->addBreak();
    // LMF
    eq->addToggle (P::eqLmfOn, "LMF");
    eq->addKnob (P::eqLmfGain, "GAIN");
    eq->addKnob (P::eqLmfHz, "FREQ", KnobStyle::Teal);
    eq->addKnob (P::eqLmfQ, "Q");
    eq->addButton (P::eqLmfNotch, "NOTCH");
    eq->addButton (P::eqLmfDiv2, juce::String::fromUTF8 ("\xc3\xb7""2"));
    eq->addBreak();
    // LF
    eq->addToggle (P::eqLfOn, "LF");
    eq->addKnob (P::eqLfGain, "GAIN");
    eq->addKnob (P::eqLfHz, "FREQ", KnobStyle::Teal);
    eq->addButton (P::eqLfPeak, "PEAK");
    eq->addButton (P::eqLfGlow, "GLOW");

    // ---- Master ------------------------------------------------------------
    make (master, "Master");
    master->addKnob (P::masterInput, "INPUT");
    master->addKnob (P::masterVGain, "V GAIN");
    master->addKnob (P::masterThd, "THD", KnobStyle::Teal);
    master->addKnob (P::masterOutput, "OUTPUT");
    master->addBreak();
    master->addToggle (P::masterPhase, "PHASE");
    master->addToggle (P::masterMute, "MUTE");
    master->addKnob (P::masterChannelL, "CH L");
    master->addKnob (P::masterChannelR, "CH R");
    master->addBreak();
    master->addCombo (P::masterStereoMode, choices::stereoMode(), {});
    master->addCombo (P::masterMeterPos, choices::meterPos(), {});
    master->addBreak();
    master->addKnob (P::monoMakerHz, "MONO", KnobStyle::Teal);
    master->addKnob (P::width, "WIDTH", KnobStyle::Teal);
    master->addToggle (P::monoMakerOn, "MONO");
    master->addToggle (P::widthOn, "WIDTH");
    master->addBreak();
    // Custom Random buttons (not parameters) — parented to content and placed
    // over the master panel by layoutContent().
    randomOne.onClick = [this] { processor.randomiseThisInstance(); };
    randomAll.onClick = [] { TealAudioProcessor::randomiseAllInstances(); };
    for (auto* b : { &randomOne, &randomAll }) content.addAndMakeVisible (*b);

    // ---- Harmonic Exciter --------------------------------------------------
    make (exciter, "Harmonic Exciter");
    exciter->addToggle (P::excOn, "ON");
    bindLed (*exciter, P::excOn);
    exciter->addBreak();
    exciter->addKnob (P::excEven, "EVEN", KnobStyle::Teal);
    exciter->addKnob (P::excOdd, "ODD", KnobStyle::Red);
    exciter->addKnob (P::excDrive, "DRIVE");
    exciter->addBreak();
    exciter->addKnob (P::excMix, "MIX", KnobStyle::Teal);
    exciter->addKnob (P::excBlend, "BLEND", KnobStyle::Teal);
    exciter->addKnob (P::excTone, "TONE");
    exciter->addBreak();
    exciter->addCombo (P::excFocus, choices::excFocus(), {});

    // ---- Character Generator ----------------------------------------------
    make (character, "Character Generator");
    character->addToggle (P::charOn, "ON");
    bindLed (*character, P::charOn);
    character->addCombo (P::charSource, choices::charSource(), {});
    character->addBreak();
    character->addKnob (P::charWow, "WOW");
    character->addKnob (P::charFlutter, "FLUTTER");
    character->addKnob (P::charBias, "BIAS");
    character->addKnob (P::charNoise, "NOISE", KnobStyle::Red);
    character->addKnob (P::charHiss, "HISS");
    character->addBreak();
    character->addCombo (P::charXfmr, choices::charXfmr(), {});
    character->addKnob (P::charMix, "MIX", KnobStyle::Teal);
    character->addKnob (P::charBlend, "BLEND", KnobStyle::Teal);
    character->addKnob (P::charAge, "AGE");

    // ---- Spectrum Analyser controls ---------------------------------------
    make (analyserCtl, "Spectrum Analyzer");
    analyserCtl->addCombo (P::anaPoint, choices::anaPoint(), {});
    analyserCtl->addButton (P::anaPeakHold, "PEAK HOLD");
    analyserCtl->addKnob (P::anaSlope, "SLOPE");

    // ---- Metering panel ----------------------------------------------------
    make (metering, "Metering");
}

//==============================================================================
void TealAudioProcessorEditor::buildToolbar()
{
    titleLabel.setText ("TEAL", juce::dontSendNotification);
    titleLabel.setFont (juce::Font (24.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, col::textBright);
    content.addAndMakeVisible (titleLabel);

    brandLabel.setText ("Channel Strip", juce::dontSendNotification);
    brandLabel.setFont (juce::Font (15.0f));
    brandLabel.setColour (juce::Label::textColourId, col::accent);
    content.addAndMakeVisible (brandLabel);

    const char* names[4] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i)
    {
        slotButtons[i].setButtonText (names[i]);
        slotButtons[i].setClickingTogglesState (false);
        slotButtons[i].onClick = [this, i] { setSlot (i); };
        content.addAndMakeVisible (slotButtons[i]);
    }

    copyButton.onClick = [this]
    {
        clipboard.clear();
        for (auto* param : processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
                if (rp->paramID != P::settingSlot)
                    clipboard[rp->paramID.toStdString()] = rp->convertFrom0to1 (rp->getValue());
    };
    pasteButton.onClick = [this]
    {
        for (auto& kv : clipboard)
            if (auto* p = processor.getApvts().getParameter (kv.first))
                p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
    };
    resetButton.onClick = [this]
    {
        for (auto* param : processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
                if (rp->paramID != P::settingSlot)
                    rp->setValueNotifyingHost (rp->getDefaultValue());
    };
    undoButton.onClick = [this] { processor.getUndoManager().undo(); };
    redoButton.onClick = [this] { processor.getUndoManager().redo(); };
    thdAllButton.onClick   = [this] { processor.applyThdToAllInstances(); };
    vgainAllButton.onClick = [this] { processor.applyVGainToAllInstances(); };

    uiButton.onClick = [this]
    {
        skin.look = (skin.look == Skin::Look::Clean) ? Skin::Look::Worn : Skin::Look::Clean;
        lookAndFeel.setSkin (skin);
        repaint();
    };

    msM.setClickingTogglesState (false);
    msS.setClickingTogglesState (false);
    msM.onClick = [this]
    {
        const int cur = (int) processor.getApvts().getRawParameterValue (P::msSolo)->load();
        setMsSolo (cur == 1 ? 0 : 1);
    };
    msS.onClick = [this]
    {
        const int cur = (int) processor.getApvts().getRawParameterValue (P::msSolo)->load();
        setMsSolo (cur == 2 ? 0 : 2);
    };

    for (auto* b : { &copyButton, &pasteButton, &resetButton, &undoButton, &redoButton,
                     &thdAllButton, &vgainAllButton, &uiButton, &msM, &msS })
        content.addAndMakeVisible (*b);

    zoomBox.addItemList ({ "100%", "125%", "150%", "175%", "200%" }, 1);
    zoomBox.setSelectedId (1, juce::dontSendNotification);
    zoomBox.onChange = [this]
    {
        static const float z[5] = { 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };
        const int idx = juce::jlimit (0, 4, zoomBox.getSelectedId() - 1);
        setZoom (z[idx]);
    };
    content.addAndMakeVisible (zoomBox);
}

//==============================================================================
void TealAudioProcessorEditor::setSlot (int slot)
{
    if (auto* p = processor.getApvts().getParameter (P::settingSlot))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) slot));
}

void TealAudioProcessorEditor::setMsSolo (int mode)
{
    if (auto* p = processor.getApvts().getParameter (P::msSolo))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) mode));
}

void TealAudioProcessorEditor::setZoom (float z)
{
    zoom = z;
    setSize (juce::roundToInt (kLogicalW * zoom), juce::roundToInt (kLogicalH * zoom));
}

//==============================================================================
void TealAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient bg (col::bgTop, 0, 0, col::bgBottom, 0, (float) getHeight(), false);
    g.setGradientFill (bg);
    g.fillAll();
}

void TealAudioProcessorEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale (zoom));
    content.setBounds (0, 0, kLogicalW, kLogicalH);
}

//==============================================================================
void TealAudioProcessorEditor::layoutContent()
{
    auto area = juce::Rectangle<int> (0, 0, kLogicalW, kLogicalH).reduced (12);

    // ---- Toolbar -----------------------------------------------------------
    auto bar = area.removeFromTop (44);
    titleLabel.setBounds (bar.removeFromLeft (90));
    brandLabel.setBounds (bar.removeFromLeft (140).withTrimmedTop (6));
    auto right = bar.removeFromRight (360);
    zoomBox.setBounds (right.removeFromRight (76).reduced (2, 10));
    uiButton.setBounds (right.removeFromRight (40).reduced (2, 12));
    vgainAllButton.setBounds (right.removeFromRight (84).reduced (2, 12));
    thdAllButton.setBounds (right.removeFromRight (64).reduced (2, 12));
    // snapshot + edit buttons centred
    auto centre = bar;
    auto place = [&] (juce::TextButton& b, int w) { b.setBounds (centre.removeFromLeft (w).reduced (2, 10)); };
    for (int i = 0; i < 4; ++i) place (slotButtons[i], 30);
    centre.removeFromLeft (10);
    place (copyButton, 52); place (pasteButton, 54); place (resetButton, 54);
    centre.removeFromLeft (10);
    place (undoButton, 48); place (redoButton, 48);
    centre.removeFromLeft (10);
    place (msM, 30); place (msS, 30);

    area.removeFromTop (8);

    // ---- Row 1 -------------------------------------------------------------
    const int rowGap = 10;
    auto row1 = area.removeFromTop (390);
    auto col = [&] (juce::Rectangle<int>& r, int w) { auto c = r.removeFromLeft (w); r.removeFromLeft (rowGap); return c; };

    filters->setBounds (col (row1, 158));
    gate->setBounds (col (row1, 232));
    compressor->setBounds (col (row1, 228));
    limiter->setBounds (col (row1, 150));

    // EQ column: response curve on top, controls below.
    auto eqCol = col (row1, 372);
    eqCurve->setBounds (eqCol.removeFromTop (92).reduced (0, 2));
    eq->setBounds (eqCol);

    master->setBounds (row1); // remainder

    area.removeFromTop (rowGap);

    // ---- Row 2 -------------------------------------------------------------
    auto row2 = area;
    metering->setBounds (col (row2, 220));
    exciter->setBounds (col (row2, 250));
    character->setBounds (col (row2, 372));

    // Analyser column: controls on top, display below.
    auto anaCol = row2;
    analyserCtl->setBounds (anaCol.removeFromTop (70));
    anaCol.removeFromTop (6);
    analyser->setBounds (anaCol);

    // ---- Metering panel internal layout -----------------------------------
    auto mArea = metering->getBounds().reduced (12);
    mArea.removeFromTop (metrics::headerHeight);
    auto grRow = mArea.removeFromTop (70);
    const int grW = grRow.getWidth() / 3;
    grGate.setBounds (grRow.removeFromLeft (grW).reduced (6, 2));
    grComp.setBounds (grRow.removeFromLeft (grW).reduced (6, 2));
    grLim.setBounds (grRow.reduced (6, 2));
    overloadLed.setBounds (mArea.removeFromTop (18).removeFromRight (18));
    meterCaption.setBounds (mArea.removeFromBottom (16));
    ppmLabel.setBounds (mArea.removeFromBottom (16));
    vuLabel.setBounds  (mArea.removeFromBottom (16));
    auto meterRow = mArea.reduced (10, 4);
    meterL.setBounds (meterRow.removeFromLeft (meterRow.getWidth() / 2 - 6));
    meterR.setBounds (meterRow.removeFromRight (meterRow.getWidth() - 6));

    // ---- Master's Random buttons -----------------------------------------
    auto mm = master->getBounds();
    randomOne.setBounds (mm.getX() + 12, mm.getBottom() - 32, 100, 22);
    randomAll.setBounds (mm.getX() + 122, mm.getBottom() - 32, 100, 22);
}

//==============================================================================
void TealAudioProcessorEditor::timerCallback()
{
    auto& m = processor.meters();

    meterL.setLevelDb (m.peakL.load());
    meterR.setLevelDb (m.peakR.load());
    meterL.update(); meterR.update();

    grGate.setGrDb (m.gateGr.load()); grGate.update();
    grComp.setGrDb (m.compGr.load()); grComp.update();
    grLim.setGrDb  (m.limGr.load());  grLim.update();

    overloadLed.setIntensity (m.overload.load() ? 1.0f : 0.0f);

    ppmLabel.setText ("PPM " + juce::String (m.ppm.load(), 1), juce::dontSendNotification);
    vuLabel.setText  ("VU " + juce::String (m.vu.load(), 1), juce::dontSendNotification);

    // Section-enable LEDs.
    for (auto& lb : ledBindings)
        if (auto* raw = processor.getApvts().getRawParameterValue (lb.second))
            lb.first->setIntensity (raw->load() > 0.5f ? 1.0f : 0.0f);

    // A/B/C/D highlight.
    const int slot = (int) processor.getApvts().getRawParameterValue (P::settingSlot)->load();
    for (int i = 0; i < 4; ++i) slotButtons[i].setToggleState (i == slot, juce::dontSendNotification);

    // M/S solo highlight.
    const int ms = (int) processor.getApvts().getRawParameterValue (P::msSolo)->load();
    msM.setToggleState (ms == 1, juce::dontSendNotification);
    msS.setToggleState (ms == 2, juce::dontSendNotification);

    // Analyser display options.
    if (analyser != nullptr)
    {
        analyser->setSlopeDbPerOct (processor.getApvts().getRawParameterValue (P::anaSlope)->load());
        analyser->setPeakHold (processor.getApvts().getRawParameterValue (P::anaPeakHold)->load() > 0.5f);
    }
}

} // namespace teal
