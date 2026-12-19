// IR check: plays a synthetic strum through the full chain with the built-in cab and with an IR file,
// drive off/on, and reports level, fizz (5-12 kHz vs 100 Hz-3 kHz) and how much the output still
// looks like the dry DI (correlation of the 4-12 kHz bands).
//   LondonIrTest <ir.wav>
#include "../Source/PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static constexpr double fs = 48000;

static double bandEnergyDb (const std::vector<float>& x, double lo, double hi)
{
    constexpr int order = 13, N = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> buf (2 * N); double e = 1e-20;
    for (size_t pos = 8192; pos + N <= x.size(); pos += N / 2)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        std::copy (x.begin() + (long) pos, x.begin() + (long) pos + N, buf.begin());
        win.multiplyWithWindowingTable (buf.data(), N);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = (int) (lo * N / fs); k < (int) (hi * N / fs); ++k) e += (double) buf[(size_t) k] * buf[(size_t) k];
    }
    return 10 * std::log10 (e);
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::cerr << "usage: LondonIrTest <ir.wav>\n"; return 2; }
    juce::ScopedJuceInitialiser_GUI gui;
    const int block = 128, len = (int) fs * 4;
    juce::Random rng (7);
    std::vector<float> di ((size_t) len, 0.0f);
    for (double hz : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63 })
    {
        const int p = (int) (fs / hz); std::vector<float> ring ((size_t) p);
        for (auto& v : ring) v = rng.nextFloat() * 2 - 1;
        for (int i = 0; i < len; ++i) { const int a = i % p, b = (i + 1) % p; di[(size_t) i] += 0.08f * ring[(size_t) a];
                                        ring[(size_t) a] = 0.997f * 0.5f * (ring[(size_t) a] + ring[(size_t) b]); }
    }
    auto run = [&] (bool ir, bool drive, bool cabOff = false) {
        std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
        auto& proc = dynamic_cast<LondonProcessor&> (*base);
        proc.setPlayConfigDetails (2, 2, fs, block);
        auto set = [&] (const char* id, float v) { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        for (auto* id : { "comp_on", "fz_on", "mod_on", "dbl_on", "dly_on", "rev_on", "gate_on" }) set (id, 0);
        set ("amp_ch", 0); if (cabOff) set ("cab_on", 0); set ("od_on", drive ? 1.0f : 0.0f); set ("od_drive", 0.7f);
        proc.prepareToPlay (fs, block);
        if (ir) { proc.loadImpulseResponse (juce::File (juce::String (argv[1]))); set ("cab_mode", 1); }
        juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
        // let the convolution's background loader swap the IR in
        for (int k = 0; k < 400; ++k) { buf.clear(); proc.processBlock (buf, midi); juce::Thread::sleep (2); }
        std::vector<float> out ((size_t) len);
        for (int pos = 0; pos < len; pos += block) {
            buf.clear(); buf.copyFrom (0, 0, di.data() + pos, block);
            proc.processBlock (buf, midi);
            std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + block, out.begin() + pos);
        }
        double sq = 0; for (float v : out) sq += (double) v * v;
        const double rms = 10 * std::log10 (sq / len + 1e-20);
        std::cout << (cabOff ? "cab OFF " : ir ? "IR      " : "built-in") << (drive ? "  drive ON " : "  drive off")
                  << "  rms " << juce::String (rms, 1) << " dB   fizz(5-12k vs 0.1-3k) "
                  << juce::String (bandEnergyDb (out, 5000, 12000) - bandEnergyDb (out, 100, 3000), 1) << " dB\n";
    };
    std::cout << "dry DI fizz " << juce::String (bandEnergyDb (di, 5000, 12000) - bandEnergyDb (di, 100, 3000), 1) << " dB\n";
    for (bool ir : { false, true }) for (bool d : { false, true }) run (ir, d);
    run (false, true, true);
    // the IR file's own response
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    juce::AudioBuffer<float> irb (1, (int) rd->lengthInSamples); rd->read (&irb, 0, irb.getNumSamples(), 0, true, false);
    std::cout << "IR file: " << rd->sampleRate << " Hz, " << irb.getNumSamples() << " samples, peak " << irb.getMagnitude (0, irb.getNumSamples()) << "\n";
    {
        constexpr int order = 14, N = 1 << order; juce::dsp::FFT fft (order); std::vector<float> b (2 * N, 0.0f);
        for (int i = 0; i < juce::jmin (N, irb.getNumSamples()); ++i) b[(size_t) i] = irb.getSample (0, i);
        fft.performFrequencyOnlyForwardTransform (b.data());
        for (double f : { 100.0, 500.0, 1000.0, 2000.0, 4000.0, 6000.0, 8000.0, 12000.0 })
            std::cout << "  " << f << " Hz " << juce::String (20 * std::log10 (b[(size_t) (f * N / rd->sampleRate)] + 1e-9), 1) << " dB\n";
    }
}
