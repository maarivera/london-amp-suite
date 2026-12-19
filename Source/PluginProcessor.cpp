#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "ModelData.h"

using namespace juce;
using APF = AudioParameterFloat;
using APB = AudioParameterBool;
using APC = AudioParameterChoice;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout LondonProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto flt = [&] (const char* id, const char* name, float lo, float hi, float def, float skewCentre = -1.0f, const char* unit = "")
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > lo && skewCentre < hi) r.setSkewForCentre (skewCentre);
        l.add (std::make_unique<APF> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (unit)));
    };
    auto bln = [&] (const char* id, const char* name, bool def) { l.add (std::make_unique<APB> (ParameterID { id, 1 }, name, def)); };
    auto chc = [&] (const char* id, const char* name, StringArray items, int def) { l.add (std::make_unique<APC> (ParameterID { id, 1 }, name, items, def)); };

    // I/O
    flt ("in_gain", "Input", -24, 24, 0, -1, "dB");
    flt ("out_gain", "Output", -36, 12, 0, -1, "dB");
    bln ("gate_on", "Gate", true);
    flt ("gate_thresh", "Gate Threshold", -96, -20, -68, -1, "dB");

    // Pre
    bln ("comp_on", "Comp On", false);
    flt ("comp_sustain", "Comp Sustain", 0, 1, 0.5f);
    flt ("comp_tilt", "Comp Tilt", -1, 1, 0);
    flt ("comp_mix", "Comp Mix", 0, 1, 1);
    flt ("comp_level", "Comp Level", -12, 12, 0, -1, "dB");

    bln ("od_on", "Drive On", false);
    chc ("od_clip", "Drive Clip", { "Symmetrical", "Asymmetrical" }, 0);
    flt ("od_drive", "Drive", 0, 1, 0.35f);
    flt ("od_tone", "Drive Tone", 0, 1, 0.55f);
    flt ("od_mid", "Drive Mid Boost", 0, 1, 0.5f);
    flt ("od_level", "Drive Level", -12, 12, 0, -1, "dB");

    bln ("fz_on", "Fuzz On", false);
    chc ("fz_bias", "Fuzz Bias", { "Smooth", "Spitty" }, 0);
    flt ("fz_fuzz", "Fuzz", 0, 1, 0.5f);
    flt ("fz_tone", "Fuzz Tone", 0, 1, 0.5f);
    flt ("fz_level", "Fuzz Level", -12, 12, 0, -1, "dB");

    bln ("mod_on", "Mod On", false);
    chc ("mod_type", "Mod Type", { "Tremolo", "Chorus", "Vibrato" }, 1);
    chc ("mod_wave", "Mod Wave", { "Sine", "Triangle" }, 0);
    flt ("mod_rate", "Mod Rate", 0.1f, 10.0f, 1.2f, 2.0f, "Hz");
    flt ("mod_depth", "Mod Depth", 0, 1, 0.5f);
    flt ("mod_mix", "Mod Mix", 0, 1, 0.6f);

    // Amp
    chc ("amp_ch", "Amp Channel", { "Glass", "Velvet", "Lead", "NAM", "FriedAmp" }, 0);
    bln ("amp_bright", "Amp Bright", false);
    bln ("amp_boost", "Amp Boost", false);
    const float defaults[3][6] = { { 4.0f, 5.0f, 5.5f, 6.0f, 5.5f, 5.5f },
                                   { 3.5f, 5.5f, 4.5f, 6.0f, 5.0f, 5.5f },
                                   { 6.0f, 5.5f, 6.0f, 5.5f, 5.0f, 5.0f } };
    const char* knobs[6] = { "gain", "bass", "mid", "treble", "presence", "master" };
    const char* chNames[3] = { "Glass", "Velvet", "Lead" };
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 6; ++k)
        {
            const auto id = "a" + String (c) + "_" + knobs[k];
            const auto name = String (chNames[c]) + " " + String (knobs[k]).substring (0, 1).toUpperCase() + String (knobs[k]).substring (1);
            l.add (std::make_unique<APF> (ParameterID { id, 1 }, name, NormalisableRange<float> (0, 10), defaults[c][k]));
        }

    // NAM capture channel
    flt ("nam_in", "NAM Input", -24, 24, 0, -1, "dB");
    flt ("nam_out", "NAM Output", -24, 24, 0, -1, "dB");
    bln ("nam_norm", "NAM Normalize", true);
    flt ("nam_bass", "NAM Bass", 0, 10, 5);
    flt ("nam_mid", "NAM Middle", 0, 10, 5);
    flt ("nam_treble", "NAM Treble", 0, 10, 5);
    flt ("nam_presence", "NAM Presence", 0, 10, 5);

    // FriedAmp (BE-100 style head around the built-in capture; Bright and Boost are amp_bright / amp_boost)
    bln ("fa_fat", "FriedAmp Fat", false);
    bln ("fa_c45", "FriedAmp C45", false);
    chc ("fa_mode", "FriedAmp Sat / Voice", { "Sat", "Off", "Voice" }, 1);
    {
        const char* ids[6]   = { "fa_gain", "fa_bass", "fa_mid", "fa_treble", "fa_presence", "fa_master" };
        const char* names[6] = { "Gain", "Bass", "Middle", "Treble", "Presence", "Master" };
        const float defs[6]  = { 5.0f, 5.0f, 6.0f, 5.5f, 5.5f, 5.0f };
        for (int k = 0; k < 6; ++k)
            flt (ids[k], ("FriedAmp " + String (names[k])).toRawUTF8(), 0, 10, defs[k]);
    }

    // EQ
    bln ("eq_on", "EQ On", false);
    for (int i = 0; i < 9; ++i)
        flt (("eq_b" + String (i)).toRawUTF8(), ("EQ " + String ((int) london::GraphicEQ::freqs[(size_t) i]) + " Hz").toRawUTF8(), -12, 12, 0, -1, "dB");
    flt ("eq_hpf", "EQ Low Cut", 20, 400, 20, 80, "Hz");
    flt ("eq_lpf", "EQ High Cut", 2000, 20000, 20000, 8000, "Hz");

    // Cab
    bln ("cab_on", "Cab On", true);
    chc ("cab_mode", "Cab Mode", { "Built-in", "IR File" }, 0);
    chc ("cab_type", "Cabinet", { "1x12 Open Back", "2x12 Open Back", "4x12 Closed Back" }, 0);
    chc ("cab_mic", "Mic", { "Dynamic", "Ribbon", "Condenser" }, 0);
    flt ("cab_pos", "Mic Position", 0, 1, 0.3f);
    flt ("cab_dist", "Mic Distance", 0, 1, 0.2f);

    // Cab IRs: two slots (A, B) blended by ir_mix; each with its own level, cuts, length, delay and phase
    flt ("ir_mix", "IR A/B Mix", 0, 1, 0.5f);
    for (int slot = 0; slot < numIrSlots; ++slot)
    {
        const String pre = slot == 0 ? "IR A " : "IR B ";
        flt (irParam (slot, "level").toRawUTF8(),   (pre + "Level").toRawUTF8(),    -24, 12, 0, -1, "dB");
        flt (irParam (slot, "lowcut").toRawUTF8(),  (pre + "Low Cut").toRawUTF8(),  20, 800, 20, 120, "Hz");
        flt (irParam (slot, "highcut").toRawUTF8(), (pre + "High Cut").toRawUTF8(), 1500, 20000, 20000, 6000, "Hz");
        flt (irParam (slot, "length").toRawUTF8(),  (pre + "Length").toRawUTF8(),   5, 2000, 2000, 200, "ms");
        flt (irParam (slot, "delay").toRawUTF8(),   (pre + "Delay").toRawUTF8(),    0, 5, 0, 1, "ms");
        bln (irParam (slot, "invert").toRawUTF8(),  (pre + "Phase Invert").toRawUTF8(), false);
    }

    // Crazy: Evenflow pitch pedal
    bln ("hz_on", "Evenflow On", false);
    chc ("hz_algo", "Evenflow Algorithm", { "Detune", "Harmony", "Octave", "Shimmer" }, 1);
    flt ("hz_pitch", "Evenflow Pitch", 0, 1, 19.0f / 24.0f);   // Harmony: +7 (a fifth)
    flt ("hz_interval", "Evenflow Interval", 0, 1, 0.5f);      // Harmony: voice 2 off
    flt ("hz_mix", "Evenflow Mix", 0, 1, 0.5f);
    bln ("hz_hot", "Evenflow Hotswitch", false);

    // Output routing
    chc ("rt_mode", "Output Routing", { "Stereo", "Wet/Dry/Wet", "Dry/Wet Split" }, 0);
    flt ("rt_dry", "Dry Level", -36, 6, 0, -1, "dB");
    flt ("rt_wet", "Wet Level", -36, 6, 0, -1, "dB");

    // Metronome
    bln ("met_on", "Metronome", false);
    flt ("met_bpm", "Metronome BPM", 40, 240, 120, -1, "BPM");
    flt ("met_level", "Metronome Level", -40, 0, -12, -1, "dB");

    // Post
    bln ("dbl_on", "Doubler On", false);
    flt ("dbl_width", "Doubler Width", 0, 1, 0.8f);
    flt ("dbl_mix", "Doubler Mix", 0, 1, 0.5f);
    flt ("dbl_spread", "Doubler Spread", 0, 1, 0.5f);
    flt ("dbl_tone", "Doubler Tone", 0, 1, 0.7f);

    bln ("dly_on", "Echo On", false);
    flt ("dly_time", "Echo Time", 40, 1500, 380, 400, "ms");
    flt ("dly_fb", "Echo Feedback", 0, 1, 0.35f);
    flt ("dly_mix", "Echo Mix", 0, 1, 0.25f);
    flt ("dly_tone", "Echo Tone", 0, 1, 0.5f);
    flt ("dly_wow", "Echo Wow", 0, 1, 0.25f);
    bln ("dly_pp", "Echo Ping-Pong", false);

    bln ("rev_on", "Reverb On", true);
    chc ("rev_type", "Reverb Type", { "Hall", "Plate" }, 0);
    flt ("rev_size", "Reverb Decay", 0, 1, 0.6f);
    flt ("rev_damp", "Reverb Damping", 0, 1, 0.45f);
    flt ("rev_mix", "Reverb Mix", 0, 1, 0.2f);
    chc ("rev_tone", "Reverb Tone", { "Bright", "Dark" }, 0);

    return l;
}

/** Transparent below -1 dBFS, then a smooth knee that never exceeds 1.0. */
static inline float softLimit (float x) noexcept
{
    constexpr float knee = 0.89f;
    const float a = std::abs (x);
    if (a <= knee) return x;
    const float over = (a - knee) / (1.0f - knee);
    return std::copysign (knee + (1.0f - knee) * std::tanh (over), x);
}

//==============================================================================
// The standalone app offers up to four outputs (Wet/Dry/Wet sends the dry rig to output 3 and 4); the plugin is stereo
// unless the host asks for more.
static AudioChannelSet defaultOutputLayout()
{
    return PluginHostType::getPluginLoadedAs() == AudioProcessor::wrapperType_Standalone ? AudioChannelSet::discreteChannels (4)
                                                                                         : AudioChannelSet::stereo();
}

LondonProcessor::LondonProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", AudioChannelSet::stereo(), true)
                        .withOutput ("Output", defaultOutputLayout(), true)),
      apvts (*this, nullptr, "LONDON", createLayout())
{
    const auto err = fried.loadFromMemory (ModelData::friedamp_be_drive_nam, (size_t) ModelData::friedamp_be_drive_namSize,
                                           "FriedAmp BE-100 - BE channel, drive");
    jassert (err.isEmpty()); ignoreUnused (err);
    startTimerHz (10); // applies IR length / delay edits
}

bool LondonProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool okIn = in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
    const bool okOut = out.size() >= 1 && out.size() <= 4; // 3rd / 4th output carry the dry signal in Wet/Dry/Wet
    return okIn && okOut;
}

void LondonProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    currentSampleRate = sampleRate;
    const int maxBlock = jmax (1, samplesPerBlock);

    oversampling = std::make_unique<dsp::Oversampling<float>> (1, 3, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampling->initProcessing ((size_t) maxBlock);
    const double osRate = sampleRate * oversampling->getOversamplingFactor();
    setLatencySamples ((int) std::round (oversampling->getLatencyInSamples()));

    gate.prepare (sampleRate);
    comp.prepare (sampleRate);
    od.prepare (osRate);
    fuzz.prepare (osRate);
    amp.prepare (osRate);
    mod.prepare (sampleRate);
    eq.prepare (sampleRate);
    cab.prepare (sampleRate);
    doubler.prepare (sampleRate);
    echo.prepare (sampleRate);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    plateHpL.reset(); plateHpR.reset();

    harm.prepare (sampleRate);
    hzMix.reset (sampleRate, 0.03);
    for (auto& slot : irSlots)
    {
        slot.conv.prepare ({ sampleRate, (uint32) maxBlock, 1 });
        slot.lowCut.reset(); slot.highCut.reset();
        slot.gain.reset (sampleRate, 0.03);
    }
    dryLevel.reset (sampleRate, 0.03); wetLevel.reset (sampleRate, 0.03);
    nam.prepare (sampleRate, maxBlock);
    fried.prepare (sampleRate, maxBlock);
    for (auto* b : { &faTight, &faPreLow, &faPreMid, &faBass, &faMid, &faTreble, &faPresence }) b->reset();
    faInGain.reset (sampleRate, 0.03); faOutGain.reset (sampleRate, 0.05);
    metronome.prepare (sampleRate);
    brightShelf.reset(); boostLowCut.reset();
    brightMix.reset (sampleRate, 0.02); boostMix.reset (sampleRate, 0.02);
    loadMeasurer.reset (sampleRate, maxBlock);
    namBass.reset(); namMid.reset(); namTreble.reset(); namPresence.reset();
    revToneL.reset(); revToneR.reset();
    namInGain.reset (sampleRate, 0.03); namOutGain.reset (sampleRate, 0.03);

    mono.setSize (1, maxBlock);
    wetL.setSize (1, maxBlock);
    wetR.setSize (2, maxBlock);
    irB.setSize (1, maxBlock);
    dryBus.setSize (1, maxBlock);

    inGain.reset (sampleRate, 0.03);  outGain.reset (sampleRate, 0.03);
    for (auto* s : { &odMix, &fzMix, &compMix, &modMix, &eqMix, &cabMix, &revWet })
        s->reset (sampleRate, 0.02);

    updateParameters();
    inGain.setCurrentAndTargetValue (inGain.getTargetValue());
    outGain.setCurrentAndTargetValue (outGain.getTargetValue());
    namInGain.setCurrentAndTargetValue (namInGain.getTargetValue());
    namOutGain.setCurrentAndTargetValue (namOutGain.getTargetValue());
    faInGain.setCurrentAndTargetValue (faInGain.getTargetValue());
    faOutGain.setCurrentAndTargetValue (faOutGain.getTargetValue());
    for (auto* s : { &odMix, &fzMix, &compMix, &modMix, &eqMix, &cabMix, &revWet, &brightMix, &boostMix, &dryLevel, &wetLevel, &hzMix,
                     &irSlots[0].gain, &irSlots[1].gain })
        s->setCurrentAndTargetValue (s->getTargetValue());
}

void LondonProcessor::updateParameters()
{
    inGain.setTargetValue (Decibels::decibelsToGain (p ("in_gain")));
    outGain.setTargetValue (Decibels::decibelsToGain (p ("out_gain")));
    gate.threshDb = p ("gate_thresh");

    comp.set (p ("comp_sustain"), p ("comp_tilt"), p ("comp_mix"), p ("comp_level"));
    od.set (p ("od_drive"), p ("od_tone"), p ("od_mid"), p ("od_level"), p ("od_clip") > 0.5f);
    fuzz.set (p ("fz_fuzz"), p ("fz_tone"), p ("fz_level"), p ("fz_bias") > 0.5f);
    mod.set ((int) p ("mod_type"), p ("mod_rate"), p ("mod_depth"), p ("mod_mix"), p ("mod_wave") > 0.5f);

    // amp front-end switches: Bright (treble cap) and Boost (tight +9 dB push)
    brightShelf.highShelf (sr, 2800, 5.0);
    boostLowCut.highPass (sr, 160, 0.6);
    brightMix.setTargetValue (p ("amp_bright") > 0.5f ? 1.0f : 0.0f);
    boostMix.setTargetValue (p ("amp_boost") > 0.5f ? 1.0f : 0.0f);
    metronome.setBpm (p ("met_bpm"));

    const int ch = (int) p ("amp_ch");
    if (ch < namChannel)
    {
        const auto a = [&] (const char* k) { return apvts.getRawParameterValue ("a" + String (ch) + "_" + k)->load(); };
        amp.set (ch, a ("gain"), a ("bass"), a ("mid"), a ("treble"), a ("presence"), a ("master"));
    }
    else if (ch == friedChannel)
    {
        // FriedAmp. The capture is the BE channel at one drive setting, so the panel works around it the way the
        // real controls act: gain and the switches shape and level what goes into the capture; the tone stack,
        // presence and master act after it. (Bright and Boost sit in front, shared with the London head.)
        const int mode = jlimit (0, 2, (int) p ("fa_mode"));        // 0 SAT, 1 off, 2 VOICE
        const bool sat = mode == 0, voice = mode == 2, c45 = p ("fa_c45") > 0.5f;
        auto knobDb = [] (float k, double range) { return (double) (k - 5.0f) / 5.0 * range; };
        const double inDb = (p ("fa_gain") - 5.0f) * 2.4 + (sat ? 6.0 : 0.0) + (c45 ? 3.5 : 0.0);
        faTight.highPass (sr, sat ? 110.0 : 35.0, 0.7);                                         // SAT: more gain, tighter low end
        faPreLow.lowShelf (sr, 180, p ("fa_fat") > 0.5f ? 5.0 : 0.0);                           // FAT: more low-mid push
        faPreMid.peak (sr, 750, 0.8, (voice ? -4.5 : 0.0) + (c45 ? 2.0 : 0.0));                 // VOICE: scooped mids
        faBass.lowShelf (sr, 110, knobDb (p ("fa_bass"), 9.0));
        faMid.peak (sr, 700, 0.8, knobDb (p ("fa_mid"), 8.0));
        faTreble.highShelf (sr, 2400, knobDb (p ("fa_treble"), 9.0));
        faPresence.highShelf (sr, 5000, knobDb (p ("fa_presence"), 7.0));
        faInGain.setTargetValue (Decibels::decibelsToGain ((float) inDb));
        // master: +-15 dB around noon, fading to silence below 1
        const float master = p ("fa_master");
        faOutGain.setTargetValue (Decibels::decibelsToGain ((float) ((master - 5.0f) * 3.0 + friedTrimDb)) * jmin (1.0f, master)
                                  * fried.getNormalisationGain());
    }
    else
    {
        // NAM: tone controls after the capture, like a post-amp EQ (±10 dB)
        auto knobDb = [] (float k) { return (double) (k - 5.0f) * 2.0; };
        namBass.lowShelf (sr, 120, knobDb (p ("nam_bass")));
        namMid.peak (sr, 750, 0.7, knobDb (p ("nam_mid")));
        namTreble.highShelf (sr, 2500, knobDb (p ("nam_treble")));
        namPresence.highShelf (sr, 4200, knobDb (p ("nam_presence")) * 0.7);
        namInGain.setTargetValue (Decibels::decibelsToGain (p ("nam_in")));
        const float norm = p ("nam_norm") > 0.5f ? nam.getNormalisationGain() : 1.0f;
        namOutGain.setTargetValue (Decibels::decibelsToGain (p ("nam_out")) * norm);
    }

    std::array<float, 9> g {};
    for (int i = 0; i < 9; ++i) g[(size_t) i] = apvts.getRawParameterValue ("eq_b" + String (i))->load();
    eq.set (g, p ("eq_hpf"), p ("eq_lpf"));

    cab.set ((int) p ("cab_mic"), p ("cab_pos"), p ("cab_dist"), (int) p ("cab_type"));

    // IR slots: with both loaded, ir_mix blends A -> B; with one loaded it plays alone
    {
        const bool aOn = irSlots[0].loaded.load(), bOn = irSlots[1].loaded.load();
        const float m = p ("ir_mix");
        const float weight[2] = { aOn ? (bOn ? 1.0f - m : 1.0f) : 0.0f, bOn ? (aOn ? m : 1.0f) : 0.0f };
        for (int s = 0; s < numIrSlots; ++s)
        {
            auto& slot = irSlots[(size_t) s];
            auto ip = [&] (const char* k) { return apvts.getRawParameterValue (irParam (s, k))->load(); };
            slot.lowCut.highPass (sr, ip ("lowcut"), 0.707);
            slot.highCut.lowPass (sr, jmin ((double) ip ("highcut"), sr * 0.45), 0.707);
            slot.gain.setTargetValue (weight[s] * london::dbToGain (ip ("level")) * (ip ("invert") > 0.5f ? -1.0f : 1.0f));
        }
    }
    harm.set ((int) p ("hz_algo"), p ("hz_pitch"), p ("hz_interval"), p ("hz_hot") > 0.5f);
    hzMix.setTargetValue (p ("hz_on") > 0.5f ? p ("hz_mix") : 0.0f);
    dryLevel.setTargetValue (Decibels::decibelsToGain (p ("rt_dry"), -36.0f));
    wetLevel.setTargetValue (Decibels::decibelsToGain (p ("rt_wet"), -36.0f));
    doubler.set (p ("dbl_width"), p ("dbl_mix"), p ("dbl_spread"), p ("dbl_tone"));
    echo.set (p ("dly_time"), p ("dly_fb"), p ("dly_mix"), p ("dly_tone"), p ("dly_wow"), p ("dly_pp") > 0.5f);

    const bool plate = p ("rev_type") > 0.5f;
    Reverb::Parameters rp;
    const float size = p ("rev_size");
    rp.roomSize = plate ? 0.35f + 0.64f * size : 0.55f + 0.445f * size;
    rp.damping = plate ? p ("rev_damp") * 0.5f : 0.2f + p ("rev_damp") * 0.75f;
    rp.width = 1.0f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    reverb.setParameters (rp);
    plateHpL.highPass (sr, plate ? 350 : 120, 0.7);
    plateHpR.highPass (sr, plate ? 350 : 120, 0.7);
    const double revToneDb = p ("rev_tone") > 0.5f ? -7.0 : 0.0;
    revToneL.highShelf (sr, 2200, revToneDb); revToneR.highShelf (sr, 2200, revToneDb);

    compMix.setTargetValue (p ("comp_on") > 0.5f ? 1.0f : 0.0f);
    odMix.setTargetValue (p ("od_on") > 0.5f ? 1.0f : 0.0f);
    fzMix.setTargetValue (p ("fz_on") > 0.5f ? 1.0f : 0.0f);
    modMix.setTargetValue (p ("mod_on") > 0.5f ? 1.0f : 0.0f);
    eqMix.setTargetValue (p ("eq_on") > 0.5f ? 1.0f : 0.0f);
    cabMix.setTargetValue (p ("cab_on") > 0.5f ? 1.0f : 0.0f);
    revWet.setTargetValue (p ("rev_on") > 0.5f ? p ("rev_mix") : 0.0f);
}

//==============================================================================
void LondonProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    AudioProcessLoadMeasurer::ScopedTimer loadTimer (loadMeasurer, buffer.getNumSamples());
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (n == 0) return;

    if (mono.getNumSamples() < n)
    {
        // Host exceeded the announced block size: grow buffers (rare).
        mono.setSize (1, n, false, false, true);
        wetL.setSize (1, n, false, false, true);
        wetR.setSize (2, n, false, false, true);
        irB.setSize (1, n, false, false, true);
        dryBus.setSize (1, n, false, false, true);
        oversampling->initProcessing ((size_t) n);
    }

    updateParameters();

    // ---- guitar input: channel 1 of the interface ----
    float* x = mono.getWritePointer (0);
    if (numIn > 0) FloatVectorOperations::copy (x, buffer.getReadPointer (0), n);
    else           FloatVectorOperations::clear (x, n);

    // tuner feed + input meter
    {
        int w = tunerWrite.load (std::memory_order_relaxed);
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            tunerBuf[(size_t) w] = x[i];
            w = (w + 1) & (tunerSize - 1);
            pk = jmax (pk, std::abs (x[i]));
        }
        tunerWrite.store (w, std::memory_order_release);
        inputPeak = jmax (pk * inGain.getTargetValue(), inputPeak.load() * 0.9f);
        double sq = 0;
        for (int i = 0; i < n; ++i) sq += (double) x[i] * x[i];
        inputRms = (float) std::sqrt (sq / n) * inGain.getTargetValue();
    }

    const bool gateOn = p ("gate_on") > 0.5f;
    auto blend = [] (float dry, float wet, float m) { return dry + m * (wet - dry); };

    // ---- input gain, gate, compressor ----
    for (int i = 0; i < n; ++i)
    {
        float s = x[i] * inGain.getNextValue();
        if (gateOn) s = gate.process (s);
        const float cm = compMix.getNextValue();
        if (cm > 0.0f) s = blend (s, comp.process (s), cm);
        const float bm = brightMix.getNextValue();
        if (bm > 0.0f) s = blend (s, brightShelf.process (s), bm);
        const float om = boostMix.getNextValue();
        if (om > 0.0f) s = blend (s, boostLowCut.process (s) * 2.8f, om);
        x[i] = s;
    }

    const int ampCh = (int) p ("amp_ch");
    const bool namMode = ampCh == namChannel, friedMode = ampCh == friedChannel;

    // ---- oversampled nonlinear section: drive, fuzz, amp ----
    {
        dsp::AudioBlock<float> block (mono.getArrayOfWritePointers(), 1, (size_t) n);
        auto up = oversampling->processSamplesUp (block);
        float* u = up.getChannelPointer (0);
        const int un = (int) up.getNumSamples();
        const int factor = (int) oversampling->getOversamplingFactor();

        for (int i = 0; i < un; ++i)
        {
            float s = u[i];
            if ((i % factor) == 0) { odMix.getNextValue(); fzMix.getNextValue(); }
            const float om = odMix.getCurrentValue(), fm = fzMix.getCurrentValue();
            if (om > 0.0f) s = blend (s, od.process (s), om);
            if (fm > 0.0f) s = blend (s, fuzz.process (s), fm);
            u[i] = namMode || friedMode ? s : amp.process (s);
        }
        oversampling->processSamplesDown (block);
    }

    // ---- NAM capture (runs at the host rate; NamEngine resamples if the capture needs it) ----
    if (namMode)
    {
        for (int i = 0; i < n; ++i) x[i] *= namInGain.getNextValue();
        if (! nam.process (x, n))
            FloatVectorOperations::multiply (x, 0.25f, n); // no capture loaded: quiet dry signal
        for (int i = 0; i < n; ++i)
            x[i] = namPresence.process (namTreble.process (namMid.process (namBass.process (x[i])))) * namOutGain.getNextValue();
    }

    // ---- FriedAmp capture (its cab is part of the capture, so the Cab stage is skipped below) ----
    if (friedMode)
    {
        for (int i = 0; i < n; ++i)
            x[i] = faPreMid.process (faPreLow.process (faTight.process (x[i]))) * faInGain.getNextValue();
        if (! fried.process (x, n))
            FloatVectorOperations::multiply (x, 0.25f, n);
        for (int i = 0; i < n; ++i)
            x[i] = faPresence.process (faTreble.process (faMid.process (faBass.process (x[i])))) * faOutGain.getNextValue();
    }

    // ---- modulation + graphic EQ ----
    for (int i = 0; i < n; ++i)
    {
        float s = x[i];
        const float mm = modMix.getNextValue();
        if (mm > 0.0f) s = blend (s, mod.process (s), mm);
        const float em = eqMix.getNextValue();
        if (em > 0.0f) s = blend (s, eq.process (s), em);
        x[i] = s;
    }

    // ---- cabinet ----
    if (friedMode)
    {
        cabMix.skip (n);
        for (auto& slot : irSlots) slot.gain.skip (n);
    }
    else
    {
        const bool useIr = p ("cab_mode") > 0.5f && (irSlots[0].loaded.load() || irSlots[1].loaded.load());
        float* dry = wetL.getWritePointer (0);
        FloatVectorOperations::copy (dry, x, n);

        if (useIr)
        {
            // slot A convolves in place, slot B in its own buffer; each then gets its cuts and (blend-weighted) gain
            FloatVectorOperations::copy (irB.getWritePointer (0), x, n);
            AudioBuffer<float>* bufs[numIrSlots] = { &mono, &irB };
            for (int s = 0; s < numIrSlots; ++s)
            {
                auto& slot = irSlots[(size_t) s];
                float* y = bufs[s]->getWritePointer (0);
                if (! slot.loaded.load() && ! slot.gain.isSmoothing())
                {
                    FloatVectorOperations::clear (y, n); slot.gain.skip (n); continue; // nothing loaded here
                }
                dsp::AudioBlock<float> block (bufs[s]->getArrayOfWritePointers(), 1, (size_t) n);
                slot.conv.process (dsp::ProcessContextReplacing<float> (block));
                for (int i = 0; i < n; ++i) y[i] = slot.highCut.process (slot.lowCut.process (y[i])) * slot.gain.getNextValue();
            }
            FloatVectorOperations::add (x, irB.getReadPointer (0), n);
        }
        else
        {
            for (int i = 0; i < n; ++i) x[i] = cab.process (x[i]);
            for (auto& slot : irSlots) slot.gain.skip (n);
        }
        for (int i = 0; i < n; ++i)
        {
            // bypassed cab: raw amp output, padded to roughly match the cab's loudness
            const float cm = cabMix.getNextValue();
            x[i] = blend (dry[i] * 0.5f, x[i], cm);
        }
    }

    // ---- stereo post section ----
    float* L = wetR.getWritePointer (0);
    float* R = wetR.getWritePointer (1);
    const bool dblOn = p ("dbl_on") > 0.5f, dlyOn = p ("dly_on") > 0.5f;
    const int routing = jlimit (0, 2, (int) p ("rt_mode"));

    // the dry rig (amp + cab, before the time effects), kept for Wet/Dry/Wet routing
    float* dryOut = dryBus.getWritePointer (0);
    FloatVectorOperations::copy (dryOut, x, n);
    const float dblDry = dblOn ? 1.0f - 0.4f * doubler.mix : 1.0f; // how much of the dry signal the doubler passes
    // per sample: how much of the dry signal is still in L/R (Evenflow's mix and the doubler thin it)
    float* dryCoef = irB.getWritePointer (0);

    for (int i = 0; i < n; ++i)
    {
        float l = x[i], r = x[i];

        // Evenflow (Crazy page): blends its pitch voices with the dry. Always runs so its buffers stay current.
        float vl, vr;
        harm.process (x[i], vl, vr);
        const float hm = hzMix.getNextValue();
        l = x[i] * (1.0f - hm) + vl * hm;
        r = x[i] * (1.0f - hm) + vr * hm;
        dryCoef[i] = (1.0f - hm) * dblDry;

        if (dblOn) doubler.process (l, r);

        // echo with spill-over: input is cut when off but repeats keep ringing
        float el = dlyOn ? l : 0.0f, er = dlyOn ? r : 0.0f;
        const float il = el, ir = er;
        echo.process (el, er);
        l += el - il;
        r += er - ir;

        L[i] = l; R[i] = r;
    }

    // reverb (also with spill-over)
    {
        // reuse mono buffer as reverb send
        float* sendL = x;
        float* sendR = wetL.getWritePointer (0);
        const bool revOn = p ("rev_on") > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            sendL[i] = revOn ? plateHpL.process (L[i]) : 0.0f;
            sendR[i] = revOn ? plateHpR.process (R[i]) : 0.0f;
        }
        reverb.processStereo (sendL, sendR, n);
        const float mix = p ("rev_mix");
        const bool stereo = routing == routeStereo;
        for (int i = 0; i < n; ++i)
        {
            // stereo mode ducks the whole mix under the reverb; split modes keep the dry path untouched
            const float rw = revWet.getNextValue();
            const float duck = stereo ? 1.0f - 0.3f * rw : 1.0f;
            // L/R hold dryCoef * dry + effects: take the dry out so L/R carry only the effects (the "wet")
            L[i] = (L[i] - dryCoef[i] * dryOut[i]) * duck + revToneL.process (sendL[i]) * mix * 0.6f;
            R[i] = (R[i] - dryCoef[i] * dryOut[i]) * duck + revToneR.process (sendR[i]) * mix * 0.6f;
            if (stereo) dryOut[i] *= dryCoef[i] * duck;
        }
    }

    // ---- output ----
    const bool metOn = p ("met_on") > 0.5f;
    const float metLevel = Decibels::decibelsToGain (p ("met_level"));
    if (! metOn) metronome.reset();
    // Wet/Dry/Wet with a 3rd output: dry goes there; with only two outputs it sits in the centre
    const bool dryOwnOut = routing == routeWdw && numOut >= 3;
    float pk = 0; double osq = 0;
    for (int i = 0; i < n; ++i)
    {
        const float g = outGain.getNextValue();
        const float d = dryOut[i] * dryLevel.getNextValue() * g;
        const float wg = wetLevel.getNextValue() * g;
        const float wl = L[i] * wg, wr = R[i] * wg;
        float o0, o1, o2 = 0.0f;
        if (routing == routeSplit)  { o0 = d;  o1 = 0.5f * (wl + wr); }
        else if (dryOwnOut)         { o0 = wl; o1 = wr; o2 = d; }
        else                        { o0 = wl + d; o1 = wr + d; }
        if (metOn) { const float c = metronome.process() * metLevel; o0 += c; o1 += c; }
        L[i] = softLimit (o0);
        R[i] = softLimit (o1);
        dryOut[i] = softLimit (o2);
        pk = jmax (pk, jmax (std::abs (L[i]), std::abs (R[i]), std::abs (dryOut[i])));
        osq += 0.5 * ((double) L[i] * L[i] + (double) R[i] * R[i] + (double) dryOut[i] * dryOut[i]);
    }
    outputPeak = jmax (pk, outputPeak.load() * 0.9f);
    outputRms = (float) std::sqrt (osq / n);

    if (numOut >= 2)
    {
        buffer.copyFrom (0, 0, L, n);
        buffer.copyFrom (1, 0, R, n);
        for (int c = 2; c < buffer.getNumChannels(); ++c)
        {
            if (dryOwnOut && c < numOut) buffer.copyFrom (c, 0, dryOut, n);
            else                         buffer.clear (c, 0, n);
        }
    }
    else if (numOut == 1)
    {
        float* o = buffer.getWritePointer (0);
        for (int i = 0; i < n; ++i) o[i] = 0.5f * (L[i] + R[i]);
    }
}

//==============================================================================
bool LondonProcessor::loadImpulseResponse (const File& f, int slotIndex)
{
    if (! isPositiveAndBelow (slotIndex, numIrSlots) || ! f.existsAsFile()) return false;
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;
    const int len = (int) std::min<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 2.0)); // cab IRs are short
    AudioBuffer<float> ir (1, len);
    reader->read (&ir, 0, len, 0, true, false);

    // Level-match to the built-in cab. JUCE's own normalisation leaves IRs ~10 dB quieter than the built-in
    // speaker, which lets a dry/direct-monitored guitar drown the amp. Instead, scale so the IR's average
    // magnitude response over the guitar band (100 Hz - 4 kHz, in dB) sits at irTargetDb.
    {
        constexpr int order = 15, N = 1 << order;
        dsp::FFT fft (order);
        std::vector<float> spec (2 * N, 0.0f);
        FloatVectorOperations::copy (spec.data(), ir.getReadPointer (0), std::min (len, N));
        fft.performFrequencyOnlyForwardTransform (spec.data());
        double sumDb = 0; int count = 0;
        for (int k = (int) (100.0 * N / reader->sampleRate); k <= (int) (4000.0 * N / reader->sampleRate); ++k, ++count)
            sumDb += 20.0 * std::log10 (spec[(size_t) k] + 1e-9);
        const double avgDb = count > 0 ? sumDb / count : 0.0;
        ir.applyGain ((float) Decibels::decibelsToGain (irTargetDb - avgDb));
    }

    // Drop the silent tail (below -80 dB of the peak) so it costs no CPU. The start is kept as it is: IR packs
    // time-align their mics, and blending two IRs relies on that.
    const float peak = ir.getMagnitude (0, 0, len);
    if (peak <= 0.0f) return false;
    int end = len;
    while (end > 16 && std::abs (ir.getSample (0, end - 1)) < peak * 1.0e-4f) --end;
    ir.setSize (1, end, true);

    auto& slot = irSlots[(size_t) slotIndex];
    slot.raw = std::move (ir);
    slot.rate = reader->sampleRate;
    slot.name = f.getFileNameWithoutExtension();
    slot.path = f.getFullPathName();
    slot.builtLength = slot.builtDelay = -1;
    rebuildImpulse (slotIndex);
    slot.loaded = true;
    return true;
}

/** Sends the slot's IR to its convolution, cut to the Length knob (with a short fade) and pushed back by the Delay knob. */
void LondonProcessor::rebuildImpulse (int slotIndex)
{
    auto& slot = irSlots[(size_t) slotIndex];
    const int rawLen = slot.raw.getNumSamples();
    if (rawLen == 0) return;
    const int len = jlimit (jmin (16, rawLen), rawLen, (int) std::round (p (irParam (slotIndex, "length").toRawUTF8()) * 0.001 * slot.rate));
    const int delay = jmax (0, (int) std::round (p (irParam (slotIndex, "delay").toRawUTF8()) * 0.001 * slot.rate));
    if (len == slot.builtLength && delay == slot.builtDelay) return;

    AudioBuffer<float> ir (1, delay + len);
    ir.clear();
    ir.copyFrom (0, delay, slot.raw, 0, 0, len);
    if (len < rawLen)
    {
        // raised-cosine fade over the last 10 ms (or quarter of what is left) so the cut doesn't click
        const int fade = jmax (1, jmin (len / 4, (int) (0.01 * slot.rate)));
        float* d = ir.getWritePointer (0, delay + len - fade);
        for (int k = 0; k < fade; ++k)
            d[k] *= 0.5f * (1.0f + std::cos (MathConstants<float>::pi * (float) (k + 1) / (float) fade));
    }
    slot.conv.loadImpulseResponse (std::move (ir), slot.rate, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no,
                                   dsp::Convolution::Normalise::no);
    slot.builtLength = len;
    slot.builtDelay = delay;
}

void LondonProcessor::timerCallback()
{
    for (int s = 0; s < numIrSlots; ++s)
        if (irSlots[(size_t) s].loaded.load()) rebuildImpulse (s);
}

Array<File> LondonProcessor::irFilesInFolder (const File& dir)
{
    if (! dir.isDirectory()) return {};
    auto files = dir.findChildFiles (File::findFiles, false, "*.wav;*.aif;*.aiff");
    struct ByName { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()); } } cmp;
    files.sort (cmp);
    return files;
}

String LondonProcessor::loadNamModel (const File& f)
{
    return nam.load (f); // loudness normalisation is picked up by the next audio block
}

void LondonProcessor::clearNamModel() { nam.clear(); }

void LondonProcessor::clearImpulseResponse (int slotIndex)
{
    if (! isPositiveAndBelow (slotIndex, numIrSlots)) return;
    auto& slot = irSlots[(size_t) slotIndex];
    slot.loaded = false;   // the audio thread fades the slot out; the convolution keeps its IR until then
    slot.name.clear(); slot.path.clear();
    slot.raw.setSize (0, 0);
    slot.builtLength = slot.builtDelay = -1;
}

//==============================================================================
namespace
{
struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets {
        { "Sunlit Clean",     { { "amp_ch", 0 }, { "comp_on", 1 }, { "comp_sustain", 0.45f }, { "comp_tilt", 0.2f },
                                { "a0_gain", 3.5f }, { "a0_treble", 6.5f }, { "rev_on", 1 }, { "rev_mix", 0.22f }, { "rev_size", 0.55f } } },
        { "Velvet Chords",    { { "amp_ch", 1 }, { "mod_on", 1 }, { "mod_type", 1 }, { "mod_rate", 0.8f }, { "mod_depth", 0.45f },
                                { "rev_on", 1 }, { "rev_type", 1 }, { "rev_mix", 0.28f }, { "cab_mic", 1 } } },
        { "Neo-Soul Sparkle", { { "amp_ch", 0 }, { "comp_on", 1 }, { "comp_sustain", 0.6f }, { "comp_mix", 0.7f },
                                { "mod_on", 1 }, { "mod_type", 1 }, { "mod_rate", 0.6f }, { "mod_depth", 0.35f },
                                { "dly_on", 1 }, { "dly_time", 360 }, { "dly_mix", 0.18f }, { "dly_fb", 0.25f },
                                { "rev_on", 1 }, { "rev_mix", 0.25f }, { "cab_mic", 2 }, { "cab_pos", 0.2f } } },
        { "Edge of Breakup",  { { "amp_ch", 0 }, { "a0_gain", 6.8f }, { "a0_mid", 6.5f }, { "od_on", 1 }, { "od_drive", 0.15f },
                                { "od_level", 1 }, { "od_mid", 0.7f }, { "rev_on", 1 }, { "rev_mix", 0.15f } } },
        { "Singing Lead",     { { "amp_ch", 2 }, { "a2_gain", 6.5f }, { "a2_mid", 6.5f }, { "od_on", 1 }, { "od_drive", 0.2f },
                                { "od_mid", 0.9f }, { "od_level", 4 }, { "dly_on", 1 }, { "dly_time", 450 }, { "dly_pp", 1 },
                                { "dly_mix", 0.28f }, { "dly_fb", 0.4f }, { "dbl_on", 1 }, { "dbl_mix", 0.35f },
                                { "rev_on", 1 }, { "rev_size", 0.75f }, { "rev_mix", 0.22f }, { "eq_on", 1 }, { "eq_b5", 2.0f }, { "eq_b0", -3.0f } } },
        { "Fuzzy Sky",        { { "amp_ch", 1 }, { "fz_on", 1 }, { "fz_fuzz", 0.7f }, { "fz_tone", 0.55f },
                                { "mod_on", 1 }, { "mod_type", 0 }, { "mod_rate", 4.5f }, { "mod_depth", 0.4f }, { "mod_mix", 1.0f },
                                { "rev_on", 1 }, { "rev_size", 0.8f }, { "rev_mix", 0.3f } } },
        { "Ambient Swells",   { { "amp_ch", 1 }, { "a1_master", 4.2f }, { "comp_on", 1 }, { "comp_sustain", 0.8f }, { "dly_on", 1 }, { "dly_time", 720 },
                                { "dly_fb", 0.6f }, { "dly_mix", 0.35f }, { "dly_wow", 0.5f }, { "dly_pp", 1 }, { "dbl_on", 1 },
                                { "rev_on", 1 }, { "rev_size", 0.97f }, { "rev_mix", 0.45f }, { "rev_damp", 0.3f } } },
        // big, glassy solid-state style clean: bright, a touch of squash, wide chorus, short plate
        { "80s Jazz Chorus",  { { "amp_ch", 1 }, { "a1_gain", 2.5f }, { "a1_bass", 5.0f }, { "a1_mid", 4.5f }, { "a1_treble", 6.8f },
                                { "a1_presence", 6.5f }, { "a1_master", 4.5f }, { "amp_bright", 1 },
                                { "comp_on", 1 }, { "comp_sustain", 0.4f }, { "comp_tilt", 0.15f },
                                { "mod_on", 1 }, { "mod_type", 1 }, { "mod_rate", 0.9f }, { "mod_depth", 0.6f }, { "mod_mix", 0.75f },
                                { "dbl_on", 1 }, { "dbl_width", 1.0f }, { "dbl_mix", 0.3f }, { "dbl_spread", 0.35f },
                                { "dly_on", 1 }, { "dly_time", 340 }, { "dly_fb", 0.2f }, { "dly_mix", 0.14f }, { "dly_wow", 0.1f },
                                { "rev_on", 1 }, { "rev_type", 1 }, { "rev_size", 0.5f }, { "rev_mix", 0.2f },
                                { "cab_type", 1 }, { "cab_mic", 2 }, { "cab_pos", 0.25f }, { "cab_dist", 0.3f } } },
        // classic rock crunch: lead channel pushed by a light, mid-heavy drive into a 4x12
        { "Rock",             { { "amp_ch", 2 }, { "a2_gain", 5.5f }, { "a2_bass", 5.5f }, { "a2_mid", 6.5f }, { "a2_treble", 6.0f },
                                { "a2_presence", 5.5f }, { "a2_master", 5.5f },
                                { "od_on", 1 }, { "od_drive", 0.12f }, { "od_tone", 0.55f }, { "od_mid", 0.6f }, { "od_level", 3 },
                                { "rev_on", 1 }, { "rev_size", 0.45f }, { "rev_mix", 0.12f },
                                { "cab_type", 2 }, { "cab_mic", 0 }, { "cab_pos", 0.35f }, { "cab_dist", 0.15f } } },
        // warm, round jazz clean: clean headroom, treble and presence down, ribbon mic off-axis, dark room
        { "Jazz",             { { "amp_ch", 1 }, { "a1_gain", 3.0f }, { "a1_bass", 6.2f }, { "a1_mid", 5.5f }, { "a1_treble", 3.5f },
                                { "a1_presence", 3.5f }, { "a1_master", 5.5f },
                                { "comp_on", 1 }, { "comp_sustain", 0.3f }, { "comp_tilt", -0.25f }, { "comp_mix", 0.6f },
                                { "eq_on", 1 }, { "eq_b0", -2.0f }, { "eq_b2", 1.5f }, { "eq_b7", -3.0f }, { "eq_b8", -4.0f }, { "eq_hpf", 60 },
                                { "rev_on", 1 }, { "rev_size", 0.5f }, { "rev_damp", 0.7f }, { "rev_mix", 0.14f }, { "rev_tone", 1 },
                                { "cab_type", 0 }, { "cab_mic", 1 }, { "cab_pos", 0.55f }, { "cab_dist", 0.35f } } },
        // FriedAmp BE channel (its capture includes the cab): tight, mid-forward high gain with a short room
        { "FriedAmp BE",      { { "amp_ch", 4 }, { "fa_gain", 5.5f }, { "fa_bass", 5.0f }, { "fa_mid", 6.0f },
                                { "fa_treble", 5.5f }, { "fa_presence", 5.5f }, { "fa_master", 5.0f }, { "fa_c45", 1 },
                                { "rev_on", 1 }, { "rev_size", 0.4f }, { "rev_mix", 0.1f } } },
    };
    return presets;
}
}

StringArray LondonProcessor::presetNames()
{
    StringArray s;
    for (auto& p : factoryPresets()) s.add (p.name);
    return s;
}

int LondonProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const String LondonProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, getNumPrograms()) ? String (factoryPresets()[(size_t) i].name) : String();
}

void LondonProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    currentPreset = index;

    // keep I/O levels and NAM settings, reset everything else to defaults, then apply the preset
    const StringArray keep { "in_gain", "out_gain", "gate_on", "gate_thresh",
                             "nam_in", "nam_out", "nam_norm", "nam_bass", "nam_mid", "nam_treble", "nam_presence",
                             "met_on", "met_bpm", "met_level", "rt_mode", "rt_dry", "rt_wet", "ir_mix" };
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (param))
            if (const auto id = rp->getParameterID(); ! keep.contains (id) && ! id.startsWith ("ira_") && ! id.startsWith ("irb_"))
                rp->setValueNotifyingHost (rp->getDefaultValue());

    for (auto& [id, v] : factoryPresets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

//==============================================================================
void LondonProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("irPath", irSlots[0].path, nullptr);
    state.setProperty ("irPathB", irSlots[1].path, nullptr);
    state.setProperty ("namPath", nam.getFile().getFullPathName(), nullptr);
    state.setProperty ("tunerRef", tunerReference.load(), nullptr);
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void LondonProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = ValueTree::fromXml (*xml);
            apvts.replaceState (state);
            currentPreset = state.getProperty ("preset", 0);
            tunerReference = (float) (double) state.getProperty ("tunerRef", 440.0);
            const char* keys[numIrSlots] = { "irPath", "irPathB" };
            for (int slot = 0; slot < numIrSlots; ++slot)
            {
                const String path = state.getProperty (keys[slot], "");
                if (path.isEmpty())                                                    clearImpulseResponse (slot);
                else if (path != irSlots[(size_t) slot].path || ! isImpulseLoaded (slot))
                {
                    if (! loadImpulseResponse (File (path), slot)) clearImpulseResponse (slot);
                }
                else                                                                   rebuildImpulse (slot);
            }

            const String namPath = state.getProperty ("namPath", "");
            if (namPath.isEmpty())                            clearNamModel();
            else if (File (namPath) != nam.getFile())         loadNamModel (File (namPath));
        }
}

AudioProcessorEditor* LondonProcessor::createEditor() { return new LondonEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LondonProcessor(); }
