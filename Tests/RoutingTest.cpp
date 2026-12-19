// Checks the output routing (Stereo / Wet-Dry-Wet / Dry-Wet split) and the two IR slots
// (blend, phase invert, length, delay). Writes its test IRs to a temp folder. Exit code 0 = all passed.
//   LondonRoutingTest
#include "../Source/PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static constexpr double fs = 48000;
static constexpr int block = 128;
static int failures = 0;

static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok) ++failures;
}

static double db (double rmsSq) { return 10.0 * std::log10 (rmsSq + 1e-20); }

/** Decaying noise, low-passed: roughly cab-like. */
static juce::File writeIr (const juce::File& dir, const juce::String& name, int seed, int len)
{
    juce::Random rng (seed);
    juce::AudioBuffer<float> b (1, len);
    float lp = 0;
    for (int i = 0; i < len; ++i)
    {
        lp += 0.3f * ((rng.nextFloat() * 2 - 1) - lp);
        b.setSample (0, i, lp * std::exp (-(float) i / (0.02f * (float) fs)));
    }
    auto f = dir.getChildFile (name);
    f.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (f), fs, 1, 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, len);
    return f;
}

struct Rig
{
    std::unique_ptr<juce::AudioProcessor> base { createPluginFilter() };
    LondonProcessor& proc = dynamic_cast<LondonProcessor&> (*base);
    int outs;

    explicit Rig (int numOuts) : outs (numOuts)
    {
        proc.setPlayConfigDetails (2, outs, fs, block);
        for (auto* id : { "comp_on", "od_on", "fz_on", "mod_on", "dbl_on", "dly_on", "rev_on", "gate_on", "eq_on" }) set (id, 0);
        proc.prepareToPlay (fs, block);
    }
    void set (const juce::String& id, float v)
    {
        auto* prm = proc.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }
    /** Lets the convolution's background loader swap new IRs in. */
    void settle()
    {
        juce::AudioBuffer<float> buf (juce::jmax (2, outs), block); juce::MidiBuffer midi;
        for (int k = 0; k < 300; ++k) { buf.clear(); proc.processBlock (buf, midi); juce::Thread::sleep (2); }
    }
    /** Feeds `in` (then silence up to len) and returns every output channel. */
    juce::AudioBuffer<float> run (const std::vector<float>& in, int len)
    {
        juce::AudioBuffer<float> out (outs, len), buf (juce::jmax (2, outs), block); juce::MidiBuffer midi;
        for (int pos = 0; pos < len; pos += block)
        {
            buf.clear();
            for (int i = 0; i < block; ++i) if (pos + i < (int) in.size()) buf.setSample (0, i, in[(size_t) (pos + i)]);
            proc.processBlock (buf, midi);
            for (int c = 0; c < outs; ++c) out.copyFrom (c, pos, buf, c, 0, juce::jmin (block, len - pos));
        }
        return out;
    }
};

static double energy (const juce::AudioBuffer<float>& b, int ch, int from = 0, int to = -1)
{
    if (to < 0) to = b.getNumSamples();
    double e = 0; for (int i = from; i < to; ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return e / juce::jmax (1, to - from);
}

static double diffEnergy (const juce::AudioBuffer<float>& a, int ca, const juce::AudioBuffer<float>& b, int cb)
{
    double e = 0; for (int i = 0; i < a.getNumSamples(); ++i) { const double d = a.getSample (ca, i) - b.getSample (cb, i); e += d * d; }
    return e / a.getNumSamples();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("london_routing_test");
    dir.createDirectory();
    const auto irA = writeIr (dir, "a_cab.wav", 3, (int) (0.25 * fs));
    const auto irB = writeIr (dir, "b_cab.wav", 9, (int) (0.25 * fs));

    // half a second of a plucked-ish tone, then silence (to hear effect tails)
    const int len = (int) fs * 2;
    std::vector<float> note ((size_t) (fs / 2));
    for (size_t i = 0; i < note.size(); ++i) note[i] = 0.1f * std::sin (2.0f * 3.14159f * 196.0f * (float) i / (float) fs) * std::exp (-(float) i / 12000.0f);

    std::cout << "Routing\n";
    {
        // with no effects on, Wet/Dry/Wet puts everything on output 3/4 and nothing on 1/2
        Rig r (4); r.set ("rt_mode", 1);
        auto o = r.run (note, len);
        check (db (energy (o, 0)) < -120 && db (energy (o, 1)) < -120, "WDW, effects off: outputs 1/2 silent");
        check (db (energy (o, 2)) > -60 && diffEnergy (o, 2, o, 3) < 1e-12, "WDW, effects off: dry on outputs 3 and 4");
    }
    {
        // reverb + echo: wet on 1/2 keeps ringing after the note, dry on 3 stops with the note
        Rig r (4); r.set ("rt_mode", 1); r.set ("rev_on", 1); r.set ("dly_on", 1);
        auto o = r.run (note, len);
        const int tail = (int) (1.2 * fs);
        check (db (energy (o, 0, tail)) > -90, "WDW: outputs 1/2 carry the effect tails");
        check (db (energy (o, 2, tail)) < db (energy (o, 0, tail)) - 30, "WDW: output 3 has no effect tail");
        std::cout << "        tail level  wet " << juce::String (db (energy (o, 0, tail)), 1) << " dB   dry " << juce::String (db (energy (o, 2, tail)), 1) << " dB\n";
    }
    {
        // with only two outputs, WDW = stereo mix (dry in the centre); with echo only it matches Stereo exactly
        // (Stereo lets the reverb duck and the doubler thin the dry; WDW keeps the dry untouched)
        Rig a (2), b (2);
        for (auto* r : { &a, &b }) r->set ("dly_on", 1);
        b.set ("rt_mode", 1);
        auto oa = a.run (note, len), ob = b.run (note, len);
        std::cout << "        stereo " << juce::String (db (energy (oa, 0)), 1) << " dB   difference " << juce::String (db (diffEnergy (oa, 0, ob, 0)), 1) << " dB\n";
        check (db (diffEnergy (oa, 0, ob, 0)) < db (energy (oa, 0)) - 100 && db (diffEnergy (oa, 1, ob, 1)) < db (energy (oa, 1)) - 100,
               "WDW on 2 outputs (no reverb) == Stereo");
    }
    {
        // Wet level fully down (-36 dB = off) in Stereo: only the dry remains, equal to the WDW dry output
        Rig a (2), b (4);
        a.set ("rev_on", 1); a.set ("rt_wet", -36);
        b.set ("rev_on", 1); b.set ("rt_mode", 1);
        auto oa = a.run (note, len), ob = b.run (note, len);
        // Stereo ducks the dry under the reverb by 0.3 * mix: compare with that applied
        const double ratio = energy (oa, 0) / energy (ob, 2);
        check (std::abs (10 * std::log10 (ratio) - 20 * std::log10 (1.0 - 0.3 * 0.2)) < 0.1, "Stereo dry level == WDW dry (apart from the reverb duck)");
    }
    {
        // Dry/Wet split: output 1 dry only, output 2 effects only
        Rig r (2); r.set ("rt_mode", 2); r.set ("rev_on", 1);
        auto o = r.run (note, len);
        const int tail = (int) (1.2 * fs);
        check (db (energy (o, 0)) > -60 && db (energy (o, 0, tail)) < db (energy (o, 1, tail)) - 30, "Split: output 1 dry, output 2 wet");
        Rig q (2); q.set ("rt_mode", 2);
        auto o2 = q.run (note, len);
        check (db (energy (o2, 1)) < -120, "Split, effects off: output 2 silent");
    }

    std::cout << "IR slots\n";
    std::vector<float> click (1, 0.05f);
    {
        Rig r (2); r.set ("cab_mode", 1);
        check (r.proc.loadImpulseResponse (irA, 0), "load IR into slot A");
        r.settle();
        auto oA = r.run (note, len);
        check (db (energy (oA, 0)) > -60, "slot A alone plays");

        // same IR in B with the phase flipped, 50/50: the two cancel
        r.set ("irb_invert", 1); r.set ("ir_mix", 0.5f);
        check (r.proc.loadImpulseResponse (irA, 1), "load the same IR into slot B");
        r.settle();
        auto oC = r.run (note, len);
        check (db (energy (oC, 0)) < db (energy (oA, 0)) - 60, "A + inverted A cancel (blend and phase invert work)");
        std::cout << "        A alone " << juce::String (db (energy (oA, 0)), 1) << " dB   A + inv(A) " << juce::String (db (energy (oC, 0)), 1) << " dB\n";

        // mix fully to B, B not inverted: same as A alone
        r.set ("irb_invert", 0); r.set ("ir_mix", 1.0f);
        r.settle();
        auto oB = r.run (note, len);
        check (diffEnergy (oA, 0, oB, 0) < energy (oA, 0) * 1e-6, "mix at B with the same IR == A alone");

        // B gets a different IR, now listing / clearing
        check (r.proc.loadImpulseResponse (irB, 1) && r.proc.getImpulseName (1) == "b_cab", "slot B name");
        check (LondonProcessor::irFilesInFolder (dir).size() >= 2, "folder listing finds the IRs");
        r.proc.clearImpulseResponse (1);
        r.settle();
        auto oA2 = r.run (note, len);
        check (diffEnergy (oA, 0, oA2, 0) < energy (oA, 0) * 1e-6, "after clearing B, A plays alone again");
    }
    {
        // Length: a 5 ms IR has (almost) no tail after 30 ms
        Rig a (2), b (2);
        for (auto* r : { &a, &b }) { r->set ("cab_mode", 1); r->set ("amp_ch", 1); }
        b.set ("ira_length", 5);
        a.proc.loadImpulseResponse (irA, 0); b.proc.loadImpulseResponse (irA, 0);
        a.settle(); b.settle();
        auto oa = a.run (click, (int) (0.2 * fs)), ob = b.run (click, (int) (0.2 * fs));
        const int from = (int) (0.03 * fs), to = (int) (0.1 * fs);
        check (db (energy (ob, 0, from, to)) < db (energy (oa, 0, from, to)) - 40, "Length 5 ms removes the tail");

        // Delay: 2 ms pushes the response back by ~96 samples
        Rig c (2); c.set ("cab_mode", 1); c.set ("amp_ch", 1); c.set ("ira_delay", 2.0f);
        c.proc.loadImpulseResponse (irA, 0); c.settle();
        auto oc = c.run (click, (int) (0.2 * fs));
        auto firstAbove = [] (const juce::AudioBuffer<float>& o) {
            const float pk = o.getMagnitude (0, 0, o.getNumSamples());
            for (int i = 0; i < o.getNumSamples(); ++i) if (std::abs (o.getSample (0, i)) > pk * 0.05f) return i;
            return -1; };
        const int shift = firstAbove (oc) - firstAbove (oa);
        check (std::abs (shift - 96) <= 2, "Delay 2 ms shifts the IR by 96 samples (got " + juce::String (shift) + ")");
    }
    {
        // state round trip keeps both slots
        Rig a (2);
        a.proc.loadImpulseResponse (irA, 0); a.proc.loadImpulseResponse (irB, 1);
        juce::MemoryBlock mb; a.proc.getStateInformation (mb);
        Rig b (2); b.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        check (b.proc.getImpulseName (0) == "a_cab" && b.proc.getImpulseName (1) == "b_cab", "session state restores IR A and IR B");
    }

    {
        // regression: with no IR loaded, "Choose IR..." and "Load..." must not crash (the slots used to ask each other
        // for a folder forever)
        Rig r (2); r.set ("cab_mode", 1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.proc.createEditor());
        std::function<void (juce::Component&, const juce::String&, juce::Array<juce::TextButton*>&)> findAll =
            [&] (juce::Component& c, const juce::String& t, juce::Array<juce::TextButton*>& out) {
                for (auto* ch : c.getChildren()) {
                    if (auto* tb = dynamic_cast<juce::TextButton*> (ch); tb && tb->getButtonText() == t) out.add (tb);
                    findAll (*ch, t, out); } };
        juce::Array<juce::TextButton*> choose;
        findAll (*ed, "Choose IR...", choose);
        for (auto* b : choose) b->onClick();
        juce::PopupMenu::dismissAllActiveMenus();
        check (choose.size() == 2, "Choose IR... with no IR loaded opens the list without crashing");
    }

    std::cout << "Evenflow\n";
    {
        // strongest frequency of a signal (Hann-windowed FFT, parabolic peak)
        auto peakHz = [] (const std::vector<float>& v) {
            constexpr int order = 15, N = 1 << order;
            juce::dsp::FFT fft (order); std::vector<float> b (2 * N, 0.0f);
            const size_t off = v.size() - N;
            for (int i = 0; i < N; ++i) b[(size_t) i] = v[off + (size_t) i] * (0.5f - 0.5f * std::cos (2.0f * 3.14159265f * (float) i / N));
            fft.performFrequencyOnlyForwardTransform (b.data());
            int k = 2; for (int i = 2; i < N / 2 - 1; ++i) if (b[(size_t) i] > b[(size_t) k]) k = i;
            const float a0 = b[(size_t) k - 1], a1 = b[(size_t) k], a2 = b[(size_t) k + 1];
            return ((float) k + 0.5f * (a0 - a2) / (a0 - 2 * a1 + a2)) * (float) fs / N; };
        auto runAlgo = [&] (int algo, float p01, float i01, bool hot, float inHz, int len, std::vector<float>* right = nullptr) {
            london::Harmonizer h; h.prepare (fs); h.set (algo, p01, i01, hot); h.reset();
            std::vector<float> outL ((size_t) len);
            for (int i = 0; i < len; ++i) {
                float l, r; h.process (0.3f * std::sin (2.0f * 3.14159265f * inHz * (float) i / (float) fs), l, r);
                outL[(size_t) i] = l; if (right) right->push_back (r); }
            return outL; };
        const int len = (int) fs * 2;
        const float k5th = 19.0f / 24.0f, kOct = 1.0f, kOff = 0.5f;
        auto near = [] (float got, float want) { return std::abs (got / want - 1.0f) < 0.01f; };
        float f = peakHz (runAlgo (1, k5th, kOff, false, 200, len));
        check (near (f, 200 * std::pow (2.0f, 7 / 12.0f)), "Harmony +7: 200 Hz -> " + juce::String (f, 1) + " Hz (want 299.7)");
        f = peakHz (runAlgo (1, kOct, kOff, false, 200, len));
        check (near (f, 400), "Harmony +12: 200 Hz -> " + juce::String (f, 1) + " Hz");
        f = peakHz (runAlgo (1, 0.0f, kOff, false, 200, len));
        check (near (f, 100), "Harmony -12: 200 Hz -> " + juce::String (f, 1) + " Hz");
        f = peakHz (runAlgo (2, 1.0f, 0.0f, false, 200, len));
        check (near (f, 100), "Octave down: 200 Hz -> " + juce::String (f, 1) + " Hz");
        f = peakHz (runAlgo (2, 0.0f, 1.0f, false, 200, len));
        check (near (f, 400), "Octave up: 200 Hz -> " + juce::String (f, 1) + " Hz");
        f = peakHz (runAlgo (1, k5th, kOff, true, 200, len));
        check (near (f, 2 * 299.66f), "Hotswitch adds an octave: -> " + juce::String (f, 1) + " Hz");
        std::vector<float> rr;
        auto dl = runAlgo (0, 1.0f, 0.0f, false, 400, len, &rr);
        const float fl = peakHz (dl), fr = peakHz (rr);
        check (fl < 400 && fr > 400 && near (fl, 400 * std::pow (2.0f, -0.30f / 12)) && near (fr, 400 * std::pow (2.0f, 0.30f / 12)),
               "Detune 30 cents: L " + juce::String (fl, 1) + " Hz, R " + juce::String (fr, 1) + " Hz");
        // shimmer at full decay stays bounded and finite, and repeats climb an octave
        auto sh = runAlgo (3, kOct, 1.0f, false, 200, (int) fs * 6);
        float pk = 0; bool finite = true; for (float v : sh) { pk = std::max (pk, std::abs (v)); finite &= std::isfinite (v); }
        check (finite && pk < 4.0f, "Shimmer at full decay stays bounded (peak " + juce::String (pk, 2) + ")");
    }
    {
        // in the rig: Wet/Dry/Wet keeps Evenflow off the dry output; Stereo blends it in
        Rig off (4), on (4);
        for (auto* r : { &off, &on }) { r->set ("rt_mode", 1); r->set ("amp_ch", 1); }
        on.set ("hz_on", 1); on.set ("hz_mix", 1.0f);
        auto oo = off.run (note, len), on2 = on.run (note, len);
        check (diffEnergy (oo, 2, on2, 2) < energy (oo, 2) * 1e-9, "WDW: Evenflow does not touch the dry output");
        check (db (energy (on2, 0)) > db (energy (oo, 2)) - 12, "WDW: Evenflow voices are on the wet outputs");
        bool finite = true;
        for (int algo = 0; algo < 4; ++algo)
        {
            Rig r (2); r.set ("hz_on", 1); r.set ("hz_algo", (float) algo); r.set ("hz_hot", 1); r.set ("rev_on", 1); r.set ("dly_on", 1);
            auto o = r.run (note, len);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) finite &= std::isfinite (o.getSample (c, i));
        }
        check (finite, "all four algorithms (with Hotswitch, echo, reverb) render without NaN/Inf");
    }

    if (argc > 1) // UI snapshots: Cab page with two IRs (one shortened + delayed), Post FX page in Wet/Dry/Wet
    {
        Rig r (2);
        r.proc.loadImpulseResponse (irA, 0); r.proc.loadImpulseResponse (irB, 1);
        r.set ("cab_mode", 1); r.set ("irb_length", 60); r.set ("irb_delay", 0.8f); r.set ("irb_invert", 1); r.set ("rt_mode", 1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (r.proc.createEditor());
        std::function<juce::TextButton* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& t) -> juce::TextButton* {
            for (auto* ch : c.getChildren()) {
                if (auto* tb = dynamic_cast<juce::TextButton*> (ch); tb && tb->getButtonText() == t) return tb;
                if (auto* res = find (*ch, t)) return res; }
            return nullptr; };
        r.set ("hz_on", 1);
        for (auto page : { "Cab", "Post FX", "Crazy" })
        {
            if (auto* tb = find (*ed, page)) { tb->setToggleState (true, juce::dontSendNotification); tb->onClick(); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = juce::File (juce::String (argv[1])).getChildFile (juce::String (page).removeCharacters (" ") + ".png"); f.deleteFile();
            juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        }
    }
    dir.deleteRecursively();
    std::cout << (failures == 0 ? "ALL OK" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
