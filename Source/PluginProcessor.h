#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/Effects.h"
#include "DSP/NamEngine.h"

class LondonProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LondonProcessor();
    ~LondonProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "London Amp Suite"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- shared with the editor ----
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- cab IRs: two slots (A, B) that can be blended; each has its own level, cuts, length, delay, phase ----
    static constexpr int numIrSlots = 2;
    bool loadImpulseResponse (const juce::File&, int slot = 0);
    void clearImpulseResponse (int slot = 0);
    juce::String getImpulseName (int slot = 0) const   { return irSlots[(size_t) slot].name; }
    juce::File getImpulseFile (int slot) const          { return irSlots[(size_t) slot].path.isEmpty() ? juce::File() : juce::File (irSlots[(size_t) slot].path); }
    bool isImpulseLoaded (int slot) const               { return irSlots[(size_t) slot].loaded.load(); }
    /** The IR as loaded (level-matched, before length/delay), plus its sample rate. Message thread only. */
    const juce::AudioBuffer<float>& getImpulseRaw (int slot) const { return irSlots[(size_t) slot].raw; }
    double getImpulseRate (int slot) const              { return irSlots[(size_t) slot].rate; }
    /** Parameter id for a slot: irParam (1, "level") -> "irb_level". */
    static juce::String irParam (int slot, const char* key) { return juce::String (slot == 0 ? "ira_" : "irb_") + key; }
    /** Audio files next to the given one, sorted by name (for IR browsing). */
    static juce::Array<juce::File> irFilesInFolder (const juce::File& dir);

    /** Output routing. Stereo: normal mix. Wet/Dry/Wet: outs 1/2 carry only the stereo effects, out 3 (and 4) the dry
        amp + cab; with only two outputs the dry sits in the centre. Dry/Wet Split: out 1 dry, out 2 effects. */
    enum Routing { routeStereo = 0, routeWdw, routeSplit };

    /** Loads a Neural Amp Modeler capture (.nam, A1 or A2). Returns an error message, or empty on success. */
    juce::String loadNamModel (const juce::File&);
    void clearNamModel();
    london::NamEngine& getNam() noexcept { return nam; }
    static constexpr int namChannel = 3;
    /** FriedAmp: the 5th amp channel, a built-in capture (amp + cab) with its own front panel. */
    static constexpr int friedChannel = 4;
    london::NamEngine& getFriedAmp() noexcept { return fried; }

    std::atomic<float> inputPeak { 0 }, outputPeak { 0 };
    std::atomic<float> inputRms { 0 }, outputRms { 0 };   // block RMS for the VU meters
    std::atomic<float> tunerReference { 440.0f };           // A4 reference for the tuner (saved with state)

    /** DSP load of the audio callback, 0..1 (for the CPU readout). */
    double getCpuLoad() const { return loadMeasurer.getLoadAsProportion(); }

    /** Ring buffer of recent (pre-gate) input samples for the tuner. */
    static constexpr int tunerSize = 16384;
    std::array<float, (size_t) tunerSize> tunerBuf {};
    std::atomic<int> tunerWrite { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };

    static juce::StringArray presetNames();

private:
    struct IrSlot
    {
        juce::dsp::Convolution conv { juce::dsp::Convolution::Latency { 0 } };
        juce::AudioBuffer<float> raw;          // message thread only
        double rate = 48000;
        juce::String name, path;
        std::atomic<bool> loaded { false };
        int builtLength = -1, builtDelay = -1; // samples at the IR's rate, as last sent to the convolution
        london::Biquad lowCut, highCut;
        juce::LinearSmoothedValue<float> gain;
    };

    void timerCallback() override;
    void rebuildImpulse (int slot);
    void updateParameters();
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    london::NoiseGate gate;
    london::Compressor comp;
    london::Overdrive od;
    london::Fuzz fuzz;
    london::Modulation mod;
    london::AmpModel amp;
    london::NamEngine nam;
    london::NamEngine fried;                                         // FriedAmp capture (BE channel, drive; includes its cab)
    london::Biquad faTight, faPreLow, faPreMid;                      // FriedAmp switch voicing in front of the capture
    london::Biquad faBass, faMid, faTreble, faPresence;              // FriedAmp tone stack after it
    juce::SmoothedValue<float> faInGain, faOutGain;
    london::Metronome metronome;
    london::Biquad brightShelf, boostLowCut;
    juce::LinearSmoothedValue<float> brightMix, boostMix;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    london::Biquad namBass, namMid, namTreble, namPresence;
    london::Biquad revToneL, revToneR;
    juce::SmoothedValue<float> namInGain, namOutGain;
    london::GraphicEQ eq;
    london::CabSim cab;
    london::Doubler doubler;
    london::TapeEcho echo;
    london::Harmonizer harm;
    juce::LinearSmoothedValue<float> hzMix;
    juce::Reverb reverb;
    london::Biquad plateHpL, plateHpR;

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    std::array<IrSlot, numIrSlots> irSlots;
    static constexpr double friedTrimDb = 5.5; // FriedAmp output trim: sits with the other drive sounds, see updateParameters()
    static constexpr double irTargetDb = -2.7; // level-matches typical cab IRs to the built-in cab, see loadImpulseResponse()

    juce::AudioBuffer<float> mono, wetL, wetR, irB, dryBus;
    juce::LinearSmoothedValue<float> dryLevel, wetLevel;
    juce::SmoothedValue<float> inGain, outGain;
    juce::LinearSmoothedValue<float> odMix, fzMix, compMix, modMix, eqMix, cabMix, revWet;

    int currentPreset = 0;
    double sr = 48000;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LondonProcessor)
};
