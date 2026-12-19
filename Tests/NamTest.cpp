// Loads .nam captures into the full plugin and renders a strum through the NAM channel
// at several sample rates. Checks for load errors, NaN/Inf, silence, and real-time speed.
//   LondonNamTest file1.nam [file2.nam ...]
#include "../Source/PluginProcessor.h"
#include <iostream>
#include <chrono>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool ok = true;
    for (int a = 1; a < argc; ++a)
    {
        for (double fs : { 48000.0, 44100.0, 96000.0 })
        {
            const int block = 256;
            std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
            auto& proc = dynamic_cast<LondonProcessor&> (*base);
            proc.setPlayConfigDetails (2, 2, fs, block);
            proc.prepareToPlay (fs, block);
            const auto err = proc.loadNamModel (juce::File (juce::String (argv[a])));
            if (err.isNotEmpty()) { std::cout << argv[a] << ": LOAD ERROR " << err << "\n"; ok = false; break; }
            if (auto* p = proc.apvts.getParameter ("amp_ch")) p->setValueNotifyingHost (p->convertTo0to1 (3));

            // simple decaying chord-ish test signal
            const int len = (int) fs * 3;
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double peak = 0, sumSq = 0; bool finite = true; juce::Random rng (3);
            auto t0 = std::chrono::steady_clock::now();
            for (int pos = 0; pos < len; pos += block)
            {
                const int n = std::min (block, len - pos);
                buf.setSize (2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    const double t = (pos + i) / fs;
                    const float s = (float) (0.3 * std::exp (-2.0 * std::fmod (t, 1.0)) *
                        (std::sin (2 * M_PI * 110 * t) + 0.5 * std::sin (2 * M_PI * 165 * t) + 0.3 * std::sin (2 * M_PI * 220.5 * t)));
                    buf.setSample (0, i, s); buf.setSample (1, i, 0);
                }
                proc.processBlock (buf, midi);
                for (int i = 0; i < n; ++i) { const float v = buf.getSample (0, i); finite &= std::isfinite (v); peak = std::max (peak, (double) std::abs (v)); sumSq += v * v; }
            }
            const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            const auto info = proc.getNam().getInfo();
            std::cout << juce::File (argv[a]).getFileName() << " @" << fs << "  [" << info.architecture << ", model "
                      << info.modelRate << " Hz" << (info.resampling ? ", resampled" : "") << "]  peak "
                      << juce::Decibels::gainToDecibels (peak) << " dB, rms " << juce::Decibels::gainToDecibels (std::sqrt (sumSq / len))
                      << " dB, CPU " << (100.0 * secs / 3.0) << "% of real time  " << (finite && peak > 1e-4 ? "ok" : "FAIL") << "\n";
            ok &= finite && peak > 1e-4;
        }
    }
    std::cout << (ok ? "ALL OK" : "FAILED") << std::endl;
    return ok ? 0 : 1;
}
