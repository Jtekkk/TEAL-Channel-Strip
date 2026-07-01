/*
    ==============================================================================
    TEAL Channel Strip — PluginProcessor.cpp
    ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace teal
{

//==============================================================================
// A registry of live instances, so "Random All" can retarget every strip in the
// session at once (a fast way to spread channel variation across a whole mix).
//==============================================================================
static juce::Array<TealAudioProcessor*>& liveInstances()
{
    static juce::Array<TealAudioProcessor*> instances;
    return instances;
}

//==============================================================================
TealAudioProcessor::TealAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undoManager, "TEAL", createParameterLayout())
{
    cacheParameterPointers();
    apvts.addParameterListener (pid::settingSlot, this);

    // A stable per-instance TMT seed derived from the object address gives each
    // freshly-inserted strip its own default channel character.
    tmt.setBaseSeed ((uint32_t) (juce::pointer_sized_uint) this ^ 0x7ea1c0deu);

    liveInstances().addIfNotAlreadyThere (this);
}

TealAudioProcessor::~TealAudioProcessor()
{
    apvts.removeParameterListener (pid::settingSlot, this);
    liveInstances().removeFirstMatchingValue (this);
}

//==============================================================================
void TealAudioProcessor::cacheParameterPointers()
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            paramPtrs[rp->paramID.toStdString()] = apvts.getRawParameterValue (rp->paramID);
}

//==============================================================================
bool TealAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    if (mainIn != mainOut)
        return false;

    // Sidechain (if present) may be disabled, mono or stereo.
    const auto sc = layouts.getChannelSet (true, 1);
    if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
        return false;

    return true;
}

//==============================================================================
void TealAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    currentBlockSize  = samplesPerBlock;

    filter.prepare (sampleRate, samplesPerBlock);
    gate.prepare (sampleRate, samplesPerBlock);
    comp.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate, samplesPerBlock);
    eq.prepare (sampleRate, samplesPerBlock);
    for (auto& s : thd) s.prepare (sampleRate, 2);
    exciter.prepare (sampleRate, samplesPerBlock);
    character.prepare (sampleRate, samplesPerBlock);
    vgain.prepare (sampleRate);
    stereo.prepare (sampleRate, samplesPerBlock);

    for (auto& m : peakMeter) m.prepare (sampleRate);
    for (auto& m : ppmMeter)  m.prepare (sampleRate);
    for (auto& m : vuMeter)   m.prepare (sampleRate);

    workL.assign ((size_t) samplesPerBlock, 0.0);
    workR.assign ((size_t) samplesPerBlock, 0.0);
    keyL.assign  ((size_t) samplesPerBlock, 0.0);
    keyR.assign  ((size_t) samplesPerBlock, 0.0);
    monInL.assign ((size_t) samplesPerBlock, 0.0);
    monInR.assign ((size_t) samplesPerBlock, 0.0);

    analyserBuffer.assign ((size_t) kAnalyserFifoSize, 0.0f);
    analyserFifo.reset();

    reportedLatency = kThdReserve + kExcReserve + kCharReserve + kLimReserve;
    for (auto& d : latencyComp) { d.prepare (reportedLatency); d.reset(); }
    setLatencySamples (reportedLatency);

    if (! slotsInitialised)
    {
        for (int s = 0; s < 4; ++s) captureSlot (s);
        activeSlot = (int) pval (pid::settingSlot);
        slotsInitialised = true;
    }
}

//==============================================================================
void TealAudioProcessor::pushParamsToModules()
{
    const double sr = currentSampleRate;

    // ---- Resolve TMT profiles for this block -------------------------------
    const bool analog = ((int) pval (pid::masterStereoMode)) == 0;
    const int chL = juce::jlimit (1, tmt.numProfiles(), (int) pval (pid::masterChannelL));
    const int chR = juce::jlimit (1, tmt.numProfiles(), (int) pval (pid::masterChannelR));
    tolL = tmt.get (chL - 1);
    tolR = analog ? tmt.get (chR - 1) : tolL;   // Digital => matched channels
    const double freqTrim = 0.5 * (tolL.freqTrimRatio + tolR.freqTrimRatio);

    // ---- Filters -----------------------------------------------------------
    {
        FilterStage::Params p;
        p.hpfOn = pval (pid::filterHpfOn) > 0.5f;
        p.lpfOn = pval (pid::filterLpfOn) > 0.5f;
        p.hpfHz = pval (pid::filterHpfHz) * freqTrim;
        p.lpfHz = pval (pid::filterLpfHz) * freqTrim;
        p.hpfX3 = pval (pid::filterHpfX3) > 0.5f;
        p.lpfDiv3 = pval (pid::filterLpfDiv3) > 0.5f;
        filter.setParams (p);
    }

    // ---- Gate / Expander ---------------------------------------------------
    {
        GateExpander::Params p;
        p.on = pval (pid::gateOn) > 0.5f;
        p.expander = ((int) pval (pid::gateMode)) == 1;
        p.invert = pval (pid::gateInvert) > 0.5f;
        p.thresholdDb = pval (pid::gateThreshold);
        p.thresholdRangeShift = pval (pid::gateThreshShift) > 0.5f;
        p.rangeDb = pval (pid::gateRange);
        p.ratioOrHold = p.expander ? (double) pval (pid::gateRatio)
                                   : (double) pval (pid::gateHold) * 0.001; // ms -> s
        p.releaseSec = pval (pid::gateRelease) * 0.001;
        p.releaseLinear = pval (pid::gateReleaseLin) > 0.5f;
        switch ((int) pval (pid::gateAttack))
        {
            case 0:  p.attack = GateExpander::Attack::Fast; break;
            case 2:  p.attack = GateExpander::Attack::Slow; break;
            default: p.attack = GateExpander::Attack::Med;  break;
        }
        p.scHpfHz = pval (pid::gateScHpfHz);
        p.scLpfHz = pval (pid::gateScLpfHz);
        p.scHpfHighQ = pval (pid::gateScHpfHiQ) > 0.5f;
        p.scLpfHighQ = pval (pid::gateScLpfHiQ) > 0.5f;
        p.keyListen = pval (pid::gateKeyListen) > 0.5f;
        gate.setParams (p);
    }

    // ---- Compressor --------------------------------------------------------
    {
        Compressor::Params p;
        p.on = pval (pid::compOn) > 0.5f;
        p.thresholdDb = pval (pid::compThreshold);
        p.ratio = pval (pid::compRatio);
        p.hardKnee = pval (pid::compHardKnee) > 0.5f;
        p.attackSec = pval (pid::compAttack) * 0.001;
        p.releaseSec = pval (pid::compRelease) * 0.001;
        p.autoRelease = pval (pid::compAutoRel) > 0.5f;
        p.makeupDb = pval (pid::compMakeup);
        p.mix = pval (pid::compMix) * 0.01;
        p.scHpfHz = pval (pid::compScHpfHz);
        p.ambience = pval (pid::compAmbience) > 0.5f;
        comp.setParams (p);
    }

    // ---- Limiter -----------------------------------------------------------
    {
        Limiter::Params p;
        p.on = pval (pid::limOn) > 0.5f;
        p.thresholdDb = pval (pid::limThreshold);
        p.releaseSec = pval (pid::limRelease) * 0.001;
        p.fastAttack = pval (pid::limFastAtk) > 0.5f;
        p.makeupDb = pval (pid::limMakeup);
        p.clip = pval (pid::limClip) > 0.5f;
        p.mix = pval (pid::limMix) * 0.01;
        limiter.setParams (p);
    }

    // ---- Equalizer ---------------------------------------------------------
    {
        Equalizer::Params p;
        p.eqOn = pval (pid::eqOn) > 0.5f;
        p.lf.on = pval (pid::eqLfOn) > 0.5f;
        p.lf.gainDb = pval (pid::eqLfGain);
        p.lf.freqHz = pval (pid::eqLfHz) * freqTrim;
        p.lfPeak = pval (pid::eqLfPeak) > 0.5f;
        p.lfGlow = pval (pid::eqLfGlow) > 0.5f;

        p.lmf.on = pval (pid::eqLmfOn) > 0.5f;
        p.lmf.gainDb = pval (pid::eqLmfGain);
        p.lmf.freqHz = pval (pid::eqLmfHz) * freqTrim;
        p.lmf.q = pval (pid::eqLmfQ);
        p.lmfNotch = pval (pid::eqLmfNotch) > 0.5f;
        p.lmfDiv2 = pval (pid::eqLmfDiv2) > 0.5f;

        p.hmf.on = pval (pid::eqHmfOn) > 0.5f;
        p.hmf.gainDb = pval (pid::eqHmfGain);
        p.hmf.freqHz = pval (pid::eqHmfHz) * freqTrim;
        p.hmf.q = pval (pid::eqHmfQ);
        p.hmfNotch = pval (pid::eqHmfNotch) > 0.5f;
        p.hmfX2 = pval (pid::eqHmfX2) > 0.5f;

        p.hf.on = pval (pid::eqHfOn) > 0.5f;
        p.hf.gainDb = pval (pid::eqHfGain);
        p.hf.freqHz = pval (pid::eqHfHz) * freqTrim;
        p.hfPeak = pval (pid::eqHfPeak) > 0.5f;
        p.hfSheen = pval (pid::eqHfSheen) > 0.5f;
        eq.setParams (p);
    }

    // ---- THD saturation (per-channel, TMT-trimmed) -------------------------
    {
        const double thdDb = pval (pid::masterThd);
        const double biasBase = 0.5; // neutral even/odd balance
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& tol = (ch == 0) ? tolL : tolR;
            thd[(size_t) ch].setThdDb (thdDb);
            thd[(size_t) ch].setAmount (thd[(size_t) ch].getAmount() * tol.satTrimRatio);
            thd[(size_t) ch].setBias (biasBase + tol.satBiasTrim);
        }
    }

    // ---- Harmonic exciter --------------------------------------------------
    {
        HarmonicExciter::Params p;
        p.on = pval (pid::excOn) > 0.5f;
        p.even = pval (pid::excEven) * 0.01;
        p.odd = pval (pid::excOdd) * 0.01;
        p.drive = pval (pid::excDrive) * 0.01;
        const double toneAmt = pval (pid::excTone) * 0.01;
        p.tone = (((int) pval (pid::excFocus)) == 1 ? 1.0 : -1.0) * toneAmt;
        p.mix = pval (pid::excMix) * 0.01;
        p.blend = pval (pid::excBlend) * 0.02 - 1.0; // 0..100 -> -1..+1
        exciter.setParams (p);
    }

    // ---- Character generator ----------------------------------------------
    {
        CharacterGenerator::Params p;
        p.on = pval (pid::charOn) > 0.5f;
        p.source = (CharacterGenerator::Source) (int) pval (pid::charSource);
        p.wow = pval (pid::charWow) * 0.01;
        p.flutter = pval (pid::charFlutter) * 0.01;
        p.bias = pval (pid::charBias) * 0.01;
        p.noise = pval (pid::charNoise) * 0.01;
        p.hiss = pval (pid::charHiss) * 0.01;
        p.transformer = (CharacterGenerator::Xfmr) (int) pval (pid::charXfmr);
        p.mix = pval (pid::charMix) * 0.01;
        p.blend = pval (pid::charBlend) * 0.01;
        p.age = pval (pid::charAge) * 0.01;
        character.setParams (p);
    }

    // ---- V-gain noise ------------------------------------------------------
    {
        NoiseGen::Params p;
        p.on = pval (pid::masterVGain) > 0.01f;
        p.level = pval (pid::masterVGain) * 0.01;
        p.trimRatio = 0.5 * (tolL.noiseTrimRatio + tolR.noiseTrimRatio);
        vgain.setParams (p);
    }

    // ---- Stereo tools ------------------------------------------------------
    {
        StereoTools::Params p;
        p.monoMakerOn = pval (pid::monoMakerOn) > 0.5f;
        p.monoFreqHz = pval (pid::monoMakerHz);
        p.widthOn = pval (pid::widthOn) > 0.5f;
        p.width = pval (pid::width) * 0.01; // 0..200% -> 0..2
        const int ms = (int) pval (pid::msSolo);
        p.midSolo = (ms == 1);
        p.sideSolo = (ms == 2);
        stereo.setParams (p);
    }

    // ---- Engaged-latency bookkeeping (keeps reported PDC honest) -----------
    const bool thdActive  = thd[0].getAmount() > 1.0e-6;
    const bool excActive  = (pval (pid::excOn) > 0.5f) && (pval (pid::excMix) > 0.0f)
                            && ((pval (pid::excEven) > 0.0f) || (pval (pid::excOdd) > 0.0f));
    const bool charActive = pval (pid::charOn) > 0.5f;
    const bool limClip    = (pval (pid::limOn) > 0.5f) && (pval (pid::limClip) > 0.5f);
    engagedLatency = (thdActive  ? kThdReserve  : 0)
                   + (excActive  ? kExcReserve  : 0)
                   + (charActive ? kCharReserve : 0)
                   + (limClip    ? kLimReserve  : 0);
}

//==============================================================================
void TealAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainIO = getBusBuffer (buffer, false, 0);
    const int numSamples = mainIO.getNumSamples();
    const int numCh = mainIO.getNumChannels();
    if (numSamples <= 0 || numCh <= 0)
        return;

    if ((int) workL.size() < numSamples)
    {
        workL.assign ((size_t) numSamples, 0.0);
        workR.assign ((size_t) numSamples, 0.0);
        keyL.assign  ((size_t) numSamples, 0.0);
        keyR.assign  ((size_t) numSamples, 0.0);
    }

    pushParamsToModules();

    // ---- float -> double working buffers (mono is duplicated to stereo) ----
    const float* inL = mainIO.getReadPointer (0);
    const float* inR = mainIO.getReadPointer (numCh > 1 ? 1 : 0);
    const double inputGain = dbToGain (pval (pid::masterInput));
    for (int i = 0; i < numSamples; ++i)
    {
        const double l = (double) inL[i] * inputGain;
        const double r = (double) inR[i] * inputGain;
        workL[(size_t) i] = monInL[(size_t) i] = l;
        workR[(size_t) i] = monInR[(size_t) i] = r;
    }

    // ---- Sidechain key: external (if enabled + present) else the input -----
    bool haveExtKey = false;
    if (pval (pid::dynExtKey) > 0.5f && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            const float* kL = sc.getReadPointer (0);
            const float* kR = sc.getReadPointer (sc.getNumChannels() > 1 ? 1 : 0);
            for (int i = 0; i < numSamples; ++i) { keyL[(size_t) i] = kL[i]; keyR[(size_t) i] = kR[i]; }
            haveExtKey = true;
        }
    }
    if (! haveExtKey)
        for (int i = 0; i < numSamples; ++i) { keyL[(size_t) i] = workL[(size_t) i]; keyR[(size_t) i] = workR[(size_t) i]; }

    // ---- Analyser "pre" capture (input, post-gain) -------------------------
    const bool anaPost = ((int) pval (pid::anaPoint)) == 1;
    lastAnaPost = anaPost;

    // ---- Routing selections ------------------------------------------------
    const int filterRouting = (int) pval (pid::filterRouting); // 0 In,1 SC,2 Post
    const int eqRouting      = (int) pval (pid::eqRouting);    // 0 Pre,1 Post,2 SC

    // Filters / EQ into the sidechain key where routed there.
    if (filterRouting == 1) filter.process (keyL.data(), keyR.data(), numSamples);
    if (eqRouting == 2)     eq.process     (keyL.data(), keyR.data(), numSamples);

    // Front-of-chain filtering / pre-dynamics EQ on the audio.
    if (filterRouting == 0) filter.process (workL.data(), workR.data(), numSamples);
    if (eqRouting == 0)     eq.process     (workL.data(), workR.data(), numSamples);

    // ---- Dynamics ----------------------------------------------------------
    gate.process (workL.data(), workR.data(), keyL.data(), keyR.data(), numSamples);
    comp.process (workL.data(), workR.data(), keyL.data(), keyR.data(), numSamples);
    limiter.process (workL.data(), workR.data(), numSamples);

    // Post-dynamics filtering / EQ.
    if (filterRouting == 2) filter.process (workL.data(), workR.data(), numSamples);
    if (eqRouting == 1)     eq.process     (workL.data(), workR.data(), numSamples);

    // ---- Colour: THD (per channel), exciter, character ---------------------
    for (int i = 0; i < numSamples; ++i)
    {
        workL[(size_t) i] = thd[0].process (workL[(size_t) i]);
        workR[(size_t) i] = thd[1].process (workR[(size_t) i]);
    }
    exciter.process (workL.data(), workR.data(), numSamples);
    character.process (workL.data(), workR.data(), numSamples);

    // ---- V-gain texture ----------------------------------------------------
    vgain.process (workL.data(), workR.data(), numSamples);

    // ---- Mono maker / width / M-S solo -------------------------------------
    stereo.process (workL.data(), workR.data(), numSamples);

    // ---- Output stage: TMT gain/pan, phase, mute ---------------------------
    const double outGain = dbToGain (pval (pid::masterOutput));
    const bool   invert  = pval (pid::masterPhase) > 0.5f;
    const bool   mute    = pval (pid::masterMute) > 0.5f;
    const double gL = outGain * dbToGain (tolL.gainTrimDb + 0.5 * tolL.panTrimDb) * (invert ? -1.0 : 1.0);
    const double gR = outGain * dbToGain (tolR.gainTrimDb - 0.5 * tolR.panTrimDb) * (invert ? -1.0 : 1.0);
    for (int i = 0; i < numSamples; ++i)
    {
        workL[(size_t) i] *= gL;
        workR[(size_t) i] *= gR;
    }

    // ---- Constant-latency compensation -------------------------------------
    const int compDelay = juce::jlimit (0, reportedLatency, reportedLatency - engagedLatency);
    latencyComp[0].setDelay (compDelay);
    latencyComp[1].setDelay (compDelay);
    for (int i = 0; i < numSamples; ++i)
    {
        workL[(size_t) i] = latencyComp[0].process (workL[(size_t) i]);
        workR[(size_t) i] = latencyComp[1].process (workR[(size_t) i]);
    }

    if (mute)
    {
        for (int i = 0; i < numSamples; ++i) { workL[(size_t) i] = 0.0; workR[(size_t) i] = 0.0; }
    }

    // ---- Metering ----------------------------------------------------------
    const bool meterOutput = ((int) pval (pid::masterMeterPos)) == 1;
    bool overload = false;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& pk = peakMeter[(size_t) ch];
        auto& pp = ppmMeter[(size_t) ch];
        auto& vu = vuMeter[(size_t) ch];
        const double* src = meterOutput ? (ch == 0 ? workL.data()  : workR.data())
                                        : (ch == 0 ? monInL.data() : monInR.data());
        for (int i = 0; i < numSamples; ++i)
        {
            const double s = src[i];
            pk.process (s); pp.process (s); vu.process (s);
        }
        overload = overload || pk.isOverload();
    }
    meterState.peakL.store ((float) peakMeter[0].getPeakDb());
    meterState.peakR.store ((float) peakMeter[1].getPeakDb());
    meterState.ppm.store   ((float) ppmMeter[0].getDbRelative());
    meterState.vu.store    ((float) vuMeter[0].getVu());
    meterState.gateGr.store ((float) gate.gainReductionDb());
    meterState.compGr.store ((float) comp.gainReductionDb());
    meterState.limGr.store  ((float) limiter.gainReductionDb());
    meterState.overload.store (overload);

    // ---- Analyser tap ------------------------------------------------------
    {
        int start1, size1, start2, size2;
        analyserFifo.prepareToWrite (numSamples, start1, size1, start2, size2);
        auto writeTap = [&] (int start, int count, int offset)
        {
            for (int i = 0; i < count; ++i)
            {
                const int j = offset + i;
                const float s = anaPost ? (float) (0.5 * (workL[(size_t) j] + workR[(size_t) j]))
                                        : (float) (0.5 * (keyL[(size_t) j]  + keyR[(size_t) j]));
                analyserBuffer[(size_t) (start + i)] = s;
            }
        };
        writeTap (start1, size1, 0);
        writeTap (start2, size2, size1);
        analyserFifo.finishedWrite (size1 + size2);
    }

    // ---- double -> float out (down-mix to mono if needed) ------------------
    float* outL = mainIO.getWritePointer (0);
    for (int i = 0; i < numSamples; ++i) outL[i] = (float) workL[(size_t) i];
    if (numCh > 1)
    {
        float* outR = mainIO.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i) outR[i] = (float) workR[(size_t) i];
    }

    // Clear any output channels beyond what we filled.
    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
}

//==============================================================================
int TealAudioProcessor::readAnalyser (float* dest, int maxSamples)
{
    const int ready = analyserFifo.getNumReady();
    const int toRead = juce::jmin (ready, maxSamples);
    int start1, size1, start2, size2;
    analyserFifo.prepareToRead (toRead, start1, size1, start2, size2);
    for (int i = 0; i < size1; ++i) dest[i] = analyserBuffer[(size_t) (start1 + i)];
    for (int i = 0; i < size2; ++i) dest[size1 + i] = analyserBuffer[(size_t) (start2 + i)];
    analyserFifo.finishedRead (size1 + size2);
    return size1 + size2;
}

//==============================================================================
// TMT randomisation
//==============================================================================
void TealAudioProcessor::randomiseThisInstance()
{
    auto* pL = apvts.getParameter (pid::masterChannelL);
    auto* pR = apvts.getParameter (pid::masterChannelR);
    if (pL == nullptr || pR == nullptr) return;

    // Deterministic-but-varied draw seeded by the current channel numbers.
    juce::Random rng ((juce::int64) (pval (pid::masterChannelL) + 977.0f * pval (pid::masterChannelR)) + juce::Time::getMillisecondCounter());
    const int n = tmt.numProfiles();
    const int newL = rng.nextInt (n) + 1;
    int newR = rng.nextInt (n) + 1;
    if (newR == newL) newR = (newR % n) + 1;
    pL->setValueNotifyingHost (pL->convertTo0to1 ((float) newL));
    pR->setValueNotifyingHost (pR->convertTo0to1 ((float) newR));
}

void TealAudioProcessor::randomiseAllInstances()
{
    for (auto* inst : liveInstances())
        if (inst != nullptr)
            inst->randomiseThisInstance();
}

void TealAudioProcessor::applyThdToAllInstances()
{
    const float thd = pval (pid::masterThd);
    for (auto* inst : liveInstances())
        if (inst != nullptr && inst != this)
            if (auto* p = inst->apvts.getParameter (pid::masterThd))
                p->setValueNotifyingHost (p->convertTo0to1 (thd));
}

void TealAudioProcessor::applyVGainToAllInstances()
{
    const float vg = pval (pid::masterVGain);
    for (auto* inst : liveInstances())
        if (inst != nullptr && inst != this)
            if (auto* p = inst->apvts.getParameter (pid::masterVGain))
                p->setValueNotifyingHost (p->convertTo0to1 (vg));
}

//==============================================================================
// A/B/C/D snapshots
//==============================================================================
void TealAudioProcessor::captureSlot (int slot)
{
    if (slot < 0 || slot >= 4) return;
    auto& map = slots[(size_t) slot];
    map.clear();
    for (auto& kv : paramPtrs)
        if (kv.first != pid::settingSlot)
            map[kv.first] = kv.second->load();
}

void TealAudioProcessor::applySlot (int slot)
{
    if (slot < 0 || slot >= 4) return;
    applyingSlot = true;
    for (auto& kv : slots[(size_t) slot])
    {
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
    }
    applyingSlot = false;
}

void TealAudioProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (applyingSlot) return;
    if (id == pid::settingSlot)
    {
        // May be called on the audio thread (host automation); do no allocation
        // here — just hand off to the message thread.
        const int newSlot = (int) newValue;
        if (newSlot != activeSlot)
        {
            pendingSlot.store (newSlot);
            triggerAsyncUpdate();
        }
    }
}

void TealAudioProcessor::handleAsyncUpdate()
{
    const int slot = pendingSlot.exchange (-1);
    if (slot >= 0 && slot < 4)
    {
        captureSlot (activeSlot);   // save the slot we are leaving (message thread)
        applySlot (slot);
        activeSlot = slot;
    }
}

//==============================================================================
// State
//==============================================================================
void TealAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Persist the live slot before saving.
    captureSlot (activeSlot);

    auto state = apvts.copyState();
    // Attach A/B/C/D snapshots and the TMT seed as child trees.
    juce::ValueTree extra ("TealExtra");
    extra.setProperty ("activeSlot", activeSlot, nullptr);
    for (int s = 0; s < 4; ++s)
    {
        juce::ValueTree slotTree ("Slot" + juce::String (s));
        for (auto& kv : slots[(size_t) s])
            slotTree.setProperty (juce::Identifier (kv.first), kv.second, nullptr);
        extra.appendChild (slotTree, nullptr);
    }
    state.appendChild (extra, nullptr);

    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void TealAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr) return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;

    auto extra = state.getChildWithName ("TealExtra");
    if (extra.isValid())
    {
        for (int s = 0; s < 4; ++s)
        {
            auto slotTree = extra.getChildWithName ("Slot" + juce::String (s));
            if (! slotTree.isValid()) continue;
            slots[(size_t) s].clear();
            for (int i = 0; i < slotTree.getNumProperties(); ++i)
            {
                const auto name = slotTree.getPropertyName (i);
                slots[(size_t) s][name.toString().toStdString()] = (float) slotTree[name];
            }
        }
        activeSlot = (int) extra.getProperty ("activeSlot", 0);
        slotsInitialised = true;
        state.removeChild (extra, nullptr);
    }

    apvts.replaceState (state);
}

//==============================================================================
juce::AudioProcessorEditor* TealAudioProcessor::createEditor()
{
    return new TealAudioProcessorEditor (*this);
}

} // namespace teal

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new teal::TealAudioProcessor();
}
