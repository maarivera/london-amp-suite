#pragma once
#include <juce_core/juce_core.h>
#include <memory>

namespace nam { class DSP; struct dspData; }

namespace london
{
/** Hosts a Neural Amp Modeler (.nam) capture: A1 and A2 (Full / Lite / slimmable),
    WaveNet, LSTM, ConvNet and Linear models via NeuralAmpModelerCore.

    - load() runs on the message thread (parses, builds and prewarms the model).
    - process() runs on the audio thread and never blocks: if a swap is in progress
      the block passes through untouched.
    - If the capture was trained at a different rate than the host, audio is
      resampled to the model's rate and back. */
class NamEngine
{
public:
    NamEngine();
    ~NamEngine();

    struct Info
    {
        juce::String name, architecture, version;
        double modelRate = 0;
        bool hasLoudness = false;
        double loudnessDb = 0;
        bool resampling = false;
    };

    /** Returns an empty string on success, otherwise an error message. */
    juce::String load (const juce::File& file);
    /** Same, from the bytes of a .nam file (e.g. one embedded in the plugin). */
    juce::String loadFromMemory (const void* data, size_t size, const juce::String& name);
    void clear();

    void prepare (double sampleRate, int maxBlockSize);

    /** Mono, in place. Returns false (leaving audio untouched) when no model is active. */
    bool process (float* data, int numSamples) noexcept;

    bool isLoaded() const noexcept { return loaded.load(); }
    Info getInfo() const;
    juce::File getFile() const;

    /** Gain (linear) that brings the capture to a common loudness, or 1 if unknown. */
    float getNormalisationGain() const noexcept { return normGain.load(); }

private:
    struct Slot;
    juce::String install (std::unique_ptr<nam::DSP> model, nam::dspData& config, const juce::String& name, const juce::File& f);
    std::unique_ptr<Slot> makeSlot (std::unique_ptr<nam::DSP> model, double rate, int block, juce::String& error);

    juce::SpinLock lock;            // guards `active`; audio thread only ever try-locks
    std::unique_ptr<Slot> active;
    std::atomic<bool> loaded { false };
    std::atomic<float> normGain { 1.0f };

    mutable juce::CriticalSection infoLock;
    Info info;
    juce::File file;

    double hostRate = 48000.0;
    int hostBlock = 512;
};
} // namespace london
