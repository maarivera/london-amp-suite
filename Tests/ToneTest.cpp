// Objective tone checks for the distortion paths:
//  - cab response (built-in speaker sim) at key frequencies
//  - "fizz": energy 5-12 kHz relative to 100 Hz-3 kHz after the cab
//  - aliasing: inharmonic energy for a high sine through max gain (cab off)
//  - level of each drive path into the amp
#include "../Source/PluginProcessor.h"
#include "../Source/DSP/Effects.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <map>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static constexpr double fs = 48000;

static std::vector<float> spectrum (const std::vector<float>& x)
{
    constexpr int order = 13, N = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win (N, juce::dsp::WindowingFunction<float>::blackmanHarris, false);
    std::vector<float> acc (N / 2, 0.0f), buf (2 * N);
    int frames = 0;
    for (size_t pos = 4096; pos + N <= x.size(); pos += N / 2, ++frames)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        std::copy (x.begin() + (long) pos, x.begin() + (long) pos + N, buf.begin());
        win.multiplyWithWindowingTable (buf.data(), N);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = 0; k < N / 2; ++k) acc[(size_t) k] += buf[(size_t) k] * buf[(size_t) k];
    }
    return acc;
}

static double bandDb (const std::vector<float>& p, double lo, double hi)
{
    const double binHz = fs / (2.0 * (double) p.size());
    double e = 1e-20;
    for (size_t k = (size_t) (lo / binHz); k < (size_t) (hi / binHz) && k < p.size(); ++k) e += p[k];
    return 10.0 * std::log10 (e);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int block = 128;
    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& proc = dynamic_cast<LondonProcessor&> (*base);
    proc.setPlayConfigDetails (2, 2, fs, block);
    proc.prepareToPlay (fs, block);

    // ---- built-in cab response ----
    {
        london::CabSim cab; cab.prepare (fs); cab.set (0, 0.3f, 0.2f);
        std::cout << "Cab (dynamic, pos .3, dist .2) response rel. 1 kHz:\n ";
        auto mag = [&] (double f) {
            cab.reset(); double e = 0; const int n = 48000;
            for (int i = 0; i < n; ++i) { const float y = cab.process ((float) std::sin (2 * juce::MathConstants<double>::pi * f * i / fs)); if (i > n / 2) e += y * y; }
            return 10 * std::log10 (e + 1e-20); };
        const double ref = mag (1000);
        for (double f : { 80, 120, 250, 500, 2000, 3000, 4000, 5000, 6000, 8000, 10000, 14000 })
            std::cout << " " << f << ":" << juce::String (mag (f) - ref, 1);
        std::cout << "\n";
    }

    // test signal: strummed power chord (KS strings), hot-ish pickup level
    juce::Random rng (7);
    auto makeString = [&] (double hz, int len) {
        std::vector<float> out ((size_t) len); const int p = (int) (fs / hz);
        std::vector<float> ring ((size_t) p); for (auto& v : ring) v = rng.nextFloat() * 2 - 1;
        for (int i = 0; i < len; ++i) { const int a = i % p, b = (i + 1) % p; out[(size_t) i] = ring[(size_t) a]; ring[(size_t) a] = 0.997f * 0.5f * (ring[(size_t) a] + ring[(size_t) b]); }
        return out; };
    const int len = (int) fs * 3;
    std::vector<float> chord ((size_t) len, 0.0f);
    for (double hz : { 82.41, 123.47, 164.81 }) { auto s = makeString (hz, len); for (int i = 0; i < len; ++i) chord[(size_t) i] += 0.12f * s[(size_t) i]; }
    std::vector<float> sine ((size_t) len);
    for (int i = 0; i < len; ++i) sine[(size_t) i] = 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1567.98 * i / fs);

    auto run = [&] (const std::map<juce::String, float>& params, const std::vector<float>& in) {
        proc.setCurrentProgram (0);
        for (auto* prm : proc.getParameters()) if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) r->setValueNotifyingHost (r->getDefaultValue());
        for (auto& [id, v] : params) if (auto* r = proc.apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v));
        proc.reset();
        juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
        for (int w = 0; w < (int) fs * 2; w += block) { buf.clear(); proc.processBlock (buf, midi); } // let smoothers and tails settle
        std::vector<float> out ((size_t) len);
        for (int pos = 0; pos < len; pos += block) {
            const int n = std::min (block, len - pos);
            buf.setSize (2, n, false, false, true);
            buf.copyFrom (0, 0, in.data() + pos, n); buf.clear (1, 0, n);
            proc.processBlock (buf, midi);
            std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, out.begin() + pos);
        }
        return out; };

    struct Case { const char* name; std::map<juce::String, float> p; };
    const std::vector<Case> cases {
        { "Glass clean",            { { "amp_ch", 0 }, { "a0_gain", 3 } } },
        { "Drive .6 > Glass",       { { "amp_ch", 0 }, { "a0_gain", 4 }, { "od_on", 1 }, { "od_drive", 0.6f } } },
        { "Drive 1.0 > Glass",      { { "amp_ch", 0 }, { "a0_gain", 4 }, { "od_on", 1 }, { "od_drive", 1.0f } } },
        { "Drive .3 > Lead 6",      { { "amp_ch", 2 }, { "a2_gain", 6 }, { "od_on", 1 }, { "od_drive", 0.3f } } },
        { "Fuzz .7 > Velvet",       { { "amp_ch", 1 }, { "fz_on", 1 }, { "fz_fuzz", 0.7f } } },
        { "Fuzz 1.0 tone1 > Velvet",{ { "amp_ch", 1 }, { "fz_on", 1 }, { "fz_fuzz", 1.0f }, { "fz_tone", 1.0f } } },
        { "Lead 8",                 { { "amp_ch", 2 }, { "a2_gain", 8 } } },
        { "Lead 10",                { { "amp_ch", 2 }, { "a2_gain", 10 } } },
    };
    std::cout << "\nfizz = 5-12k vs 100-3k (dB, lower is smoother)   rms dBFS\n";
    for (auto& c : cases)
    {
        auto out = run (c.p, chord);
        auto sp = spectrum (out);
        double rms = 0; for (float v : out) rms += v * v; rms = std::sqrt (rms / (double) out.size());
        std::cout << juce::String (c.name).paddedRight (' ', 26)
                  << " fizz " << juce::String (bandDb (sp, 5000, 12000) - bandDb (sp, 100, 3000), 1)
                  << "   >8k " << juce::String (bandDb (sp, 8000, 20000) - bandDb (sp, 100, 3000), 1)
                  << "   rms " << juce::String (juce::Decibels::gainToDecibels ((float) rms), 1) << "\n";
        if (argc > 1) {
            auto f = juce::File (argv[1]).getChildFile (juce::String (c.name).replaceCharacters (" .>", "___") + ".wav"); f.deleteFile();
            juce::AudioBuffer<float> b (1, len); b.copyFrom (0, 0, out.data(), len);
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (f), fs, 1, 24, {}, 0));
            if (w) w->writeFromAudioSampleBuffer (b, 0, len);
        }
    }

    std::cout << "\naliasing = inharmonic energy vs total for a 1568 Hz sine, cab off (dB, lower is cleaner)\n";
    for (auto& c : std::vector<Case> {
            { "Drive 1.0 > Lead 10", { { "amp_ch", 2 }, { "a2_gain", 10 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "cab_on", 0 } } },
            { "Fuzz 1.0 > Lead 10",  { { "amp_ch", 2 }, { "a2_gain", 10 }, { "fz_on", 1 }, { "fz_fuzz", 1.0f }, { "cab_on", 0 } } },
            { "Lead 10",             { { "amp_ch", 2 }, { "a2_gain", 10 }, { "cab_on", 0 } } },
            { "Drive 1.0 > Glass 0", { { "amp_ch", 0 }, { "a0_gain", 0 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "cab_on", 0 } } },
            { "Drive 1.0 > Glass 10",{ { "amp_ch", 0 }, { "a0_gain", 10 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "cab_on", 0 } } },
            { "Drive 1.0 gate off",  { { "amp_ch", 2 }, { "a2_gain", 10 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "cab_on", 0 }, { "gate_on", 0 }, { "comp_on", 0 } } },
            { "Drive 1.0 > Lead 10 asym", { { "amp_ch", 2 }, { "a2_gain", 10 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "od_clip", 1 }, { "cab_on", 0 } } },
            { "Drive 1.0 > Lead 10 (again)", { { "amp_ch", 2 }, { "a2_gain", 10 }, { "od_on", 1 }, { "od_drive", 1.0f }, { "cab_on", 0 } } } })
    {
        auto sp = spectrum (run (c.p, sine));
        const double binHz = fs / (2.0 * (double) sp.size());
        double harm = 1e-20, inh = 1e-20;
        for (size_t k = 2; k < sp.size(); ++k) {
            const double f = (double) k * binHz, h = f / 1567.98;
            const bool isHarm = std::abs (h - std::round (h)) * 1567.98 < 4 * binHz;
            (isHarm ? harm : inh) += sp[k]; }
        std::cout << juce::String (c.name).paddedRight (' ', 26) << " " << juce::String (10 * std::log10 (inh / (harm + inh)), 1) << " dB\n";
        if (std::getenv ("TONE_DEBUG")) {
            std::vector<std::pair<float, size_t>> pk;
            for (size_t k = 2; k < sp.size(); ++k) { const double h = (double) k * binHz / 1567.98; if (std::abs (h - std::round (h)) * 1567.98 >= 4 * binHz) pk.push_back ({ sp[k], k }); }
            std::sort (pk.rbegin(), pk.rend());
            for (int t = 0; t < 8; ++t) std::cout << "    " << (double) pk[(size_t) t].second * binHz << " Hz  " << 10 * std::log10 (pk[(size_t) t].first / harm) << " dB\n"; }
    }
    return 0;
}
