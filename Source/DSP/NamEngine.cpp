#include "NamEngine.h"

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#if defined(NAM_ENABLE_A2_FAST)
 #include "NAM/wavenet/a2_fast.h"
#endif
// AudioDSPTools' resampler is lifted from iPlug2 and expects these two iPlug constants.
namespace iplug { constexpr double PI = 3.14159265358979323846; }
#ifndef DEFAULT_BLOCK_SIZE
 #define DEFAULT_BLOCK_SIZE 512
#endif
#include "ResamplingContainer/ResamplingContainer.h"

#include <filesystem>
#include <cmath>

namespace london
{
namespace
{
constexpr double targetLoudnessDb = -18.0; // same reference the official NAM plugin normalises to

std::filesystem::path toPath (const juce::File& f)
{
   #if JUCE_WINDOWS
    return std::filesystem::path (f.getFullPathName().toWideCharPointer());
   #else
    return std::filesystem::path (f.getFullPathName().toStdString());
   #endif
}
}

//==============================================================================
struct NamEngine::Slot
{
    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<dsp::ResamplingContainer<float, 1, 12>> resampler; // null when the host rate matches
    std::vector<float> in, out;                                          // scratch for the model at its own rate
    double modelRate = 0;
    int hostBlock = 0;                                                   // largest chunk handed to the resampler

    void processAtModelRate (float** inputs, float** outputs, int n)
    {
        model->process (inputs, outputs, n);
    }
};

NamEngine::NamEngine() = default;
NamEngine::~NamEngine() = default;

std::unique_ptr<NamEngine::Slot> NamEngine::makeSlot (std::unique_ptr<nam::DSP> model, double rate, int block, juce::String& error)
{
    auto slot = std::make_unique<Slot>();
    const double trained = model->GetExpectedSampleRate();
    const bool needsResample = trained > 0 && std::abs (trained - rate) > 0.5 && ! model->SupportsArbitrarySampleRate();
    slot->modelRate = needsResample ? trained : rate;
    slot->hostBlock = block;

    int modelBlock = block;
    if (needsResample)
    {
        slot->resampler = std::make_unique<dsp::ResamplingContainer<float, 1, 12>> (trained);
        slot->resampler->Reset (rate, block);
        modelBlock = (int) std::ceil ((double) block * trained / rate) + 8;
    }

    try
    {
        model->Reset (slot->modelRate, modelBlock); // also prewarms the network
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return nullptr;
    }

    slot->in.assign ((size_t) modelBlock, 0.0f);
    slot->out.assign ((size_t) modelBlock, 0.0f);
    slot->model = std::move (model);
    return slot;
}

juce::String NamEngine::load (const juce::File& f)
{
    if (! f.existsAsFile()) return "File not found: " + f.getFullPathName();

    std::unique_ptr<nam::DSP> model;
    nam::dspData config;
    try
    {
        nam::DspLoadOptions opts;
        opts.prewarm = false; // prewarmed by Reset() in makeSlot at the real rate
        model = nam::get_dsp (toPath (f), config, opts);
    }
    catch (const std::exception& e)
    {
        return juce::String ("Could not load this NAM file: ") + e.what();
    }
    return install (std::move (model), config, f.getFileNameWithoutExtension(), f);
}

juce::String NamEngine::loadFromMemory (const void* data, size_t size, const juce::String& name)
{
    std::unique_ptr<nam::DSP> model;
    nam::dspData config;
    try
    {
        const auto* text = static_cast<const char*> (data);
        const auto json = nlohmann::json::parse (text, text + size);
        nam::DspLoadOptions opts;
        opts.prewarm = false;
        model = nam::get_dsp (json, config, opts);
    }
    catch (const std::exception& e)
    {
        return juce::String ("Could not load the NAM model: ") + e.what();
    }
    return install (std::move (model), config, name, {});
}

juce::String NamEngine::install (std::unique_ptr<nam::DSP> model, nam::dspData& config, const juce::String& name, const juce::File& f)
{
    if (model == nullptr) return "Could not load this NAM file.";
    if (model->NumInputChannels() != 1 || model->NumOutputChannels() != 1)
        return "Only mono (1 in / 1 out) NAM captures are supported.";

    Info newInfo;
    newInfo.name = name;
    newInfo.architecture = config.architecture;
    newInfo.version = config.version;
    newInfo.modelRate = model->GetExpectedSampleRate();
    newInfo.hasLoudness = model->HasLoudness();
    if (newInfo.hasLoudness) newInfo.loudnessDb = model->GetLoudness();

    // A2 captures are WaveNets with an "A2" shape; surface that in the UI when the metadata says so.
    try
    {
        if (config.metadata.is_object() && config.metadata.contains ("name") && config.metadata["name"].is_string())
        {
            const auto metaName = juce::String (config.metadata["name"].get<std::string>()).trim();
            if (metaName.isNotEmpty()) newInfo.name = metaName;
        }
        // Label the NAM generation: A2 captures are slimmable containers or WaveNets with the A2 shape.
        juce::String generation;
        if (config.architecture == "SlimmableContainer")
            generation = "A2";
        else if (config.architecture == "WaveNet")
        {
            generation = "A1";
           #if defined(NAM_ENABLE_A2_FAST)
            int channels = 0;
            if (nam::wavenet::a2_fast::is_a2_shape (config.config, &channels)) generation = "A2";
           #endif
        }
        if (generation.isNotEmpty())
            newInfo.architecture = "NAM " + generation + "  (" + newInfo.architecture + ")";
    }
    catch (...) {}

    juce::String error;
    auto slot = makeSlot (std::move (model), hostRate, hostBlock, error);
    if (slot == nullptr) return "Could not prepare this NAM model: " + error;
    newInfo.resampling = slot->resampler != nullptr;

    const float gain = newInfo.hasLoudness ? (float) std::pow (10.0, (targetLoudnessDb - newInfo.loudnessDb) / 20.0) : 1.0f;

    {
        const juce::SpinLock::ScopedLockType sl (lock);
        std::swap (active, slot);
        normGain = gain;
        loaded = true;
    }
    {
        const juce::ScopedLock sl (infoLock);
        info = newInfo;
        file = f;
    }
    return {}; // old slot (if any) is destroyed here, off the audio thread
}

void NamEngine::clear()
{
    std::unique_ptr<Slot> old;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        std::swap (active, old);
        loaded = false;
    }
    const juce::ScopedLock sl (infoLock);
    info = {};
    file = juce::File();
}

void NamEngine::prepare (double sampleRate, int maxBlockSize)
{
    hostRate = sampleRate;
    hostBlock = juce::jmax (32, maxBlockSize);

    std::unique_ptr<nam::DSP> model;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (active == nullptr) return;
        model = std::move (active->model);
        active.reset();
        loaded = false;
    }

    juce::String error;
    auto slot = makeSlot (std::move (model), hostRate, hostBlock, error);
    const bool resampling = slot != nullptr && slot->resampler != nullptr;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        active = std::move (slot);
        loaded = active != nullptr;
    }
    const juce::ScopedLock sl (infoLock);
    info.resampling = resampling;
}

bool NamEngine::process (float* data, int n) noexcept
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || active == nullptr) return false;
    auto& s = *active;

    try
    {
        if (s.resampler == nullptr)
        {
            for (int start = 0; start < n; start += (int) s.in.size())
            {
                const int len = juce::jmin ((int) s.in.size(), n - start);
                std::copy (data + start, data + start + len, s.in.data());
                float* ins[1] = { s.in.data() };
                float* outs[1] = { s.out.data() };
                s.model->process (ins, outs, len);
                std::copy (s.out.data(), s.out.data() + len, data + start);
            }
        }
        else
        {
            Slot* slot = &s;
            for (int start = 0; start < n; start += s.hostBlock)
            {
                const int len = juce::jmin (s.hostBlock, n - start);
                float* io[1] = { data + start };
                s.resampler->ProcessBlock (io, io, len, [slot] (float** in, float** out, int m) { slot->processAtModelRate (in, out, m); });
            }
        }
    }
    catch (...)
    {
        return false;
    }
    return true;
}

NamEngine::Info NamEngine::getInfo() const
{
    const juce::ScopedLock sl (infoLock);
    return info;
}

juce::File NamEngine::getFile() const
{
    const juce::ScopedLock sl (infoLock);
    return file;
}
} // namespace london
