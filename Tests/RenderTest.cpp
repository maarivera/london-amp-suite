// Offline smoke test: renders a plucked-string signal through every preset,
// checks for NaN/Inf and reports levels; also saves a UI snapshot.
#include "../Source/PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double fs = 48000; const int block = 128;
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    proc->setPlayConfigDetails (2, 2, fs, block);
    proc->prepareToPlay (fs, block);

    // Karplus-Strong E2 / A2 / D3 chord-ish strums
    juce::Random rng (1);
    auto makeString = [&] (double hz, int len) {
        std::vector<float> out ((size_t) len); const int p = (int) (fs / hz);
        std::vector<float> ring ((size_t) p); for (auto& v : ring) v = rng.nextFloat() * 2 - 1;
        for (int i = 0; i < len; ++i) { const int a = i % p, b = (i + 1) % p; out[(size_t) i] = ring[(size_t) a]; ring[(size_t) a] = 0.996f * 0.5f * (ring[(size_t) a] + ring[(size_t) b]); }
        return out; };
    const int len = (int) fs * 3;
    std::vector<float> guitar ((size_t) len, 0.0f);
    for (double hz : { 82.41, 110.0, 146.83, 196.0, 246.94, 329.63 }) {
        auto s = makeString (hz, len); for (int i = 0; i < len; ++i) guitar[(size_t) i] += 0.08f * s[(size_t) i]; }

    juce::AudioFormatManager fm; fm.registerBasicFormats();
    bool ok = true;
    for (int pr = 0; pr < proc->getNumPrograms(); ++pr)
    {
        proc->setCurrentProgram (pr);
        proc->reset();
        juce::AudioBuffer<float> outAll (2, len), buf (2, block);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < len; pos += block)
        {
            const int n = std::min (block, len - pos);
            buf.setSize (2, n, false, false, true);
            buf.copyFrom (0, 0, guitar.data() + pos, n); buf.clear (1, 0, n);
            proc->processBlock (buf, midi);
            outAll.copyFrom (0, pos, buf, 0, 0, n); outAll.copyFrom (1, pos, buf, 1, 0, n);
        }
        bool finite = true; for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) if (! std::isfinite (outAll.getSample (c, i))) finite = false;
        const float peak = outAll.getMagnitude (0, len), rms = outAll.getRMSLevel (0, 0, len);
        std::cout << juce::String (proc->getProgramName (pr)).paddedRight (' ', 20) << " peak " << juce::Decibels::gainToDecibels (peak)
                  << " dB  rms " << juce::Decibels::gainToDecibels (rms) << " dB  " << (finite ? "ok" : "NaN!") << "\n";
        ok &= finite && peak > 0.01f;
        if (argc > 1) {
            auto f = juce::File (argv[1]).getChildFile (juce::String (pr) + ".wav");
            f.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (f), fs, 2, 24, {}, 0));
            if (w) w->writeFromAudioSampleBuffer (outAll, 0, len);
        }
    }

    if (argc > 1)
    {
        proc->setCurrentProgram (4);
        if (argc > 2 && juce::String (argv[2]) == "flip") // every switch, lamp and selector in its other state
        {
            auto& hp = dynamic_cast<LondonProcessor&> (*proc);
            for (auto* id : { "amp_bright", "amp_boost", "eq_on", "comp_on", "od_on", "fz_on", "mod_on", "dbl_on", "dly_on", "rev_on",
                              "od_clip", "fz_bias", "mod_wave", "dly_pp", "rev_tone", "rev_type" })
                if (auto* prm = hp.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
            for (int i = 0; i < 9; ++i) if (auto* prm = hp.apvts.getParameter ("eq_b" + juce::String (i))) prm->setValueNotifyingHost ((float) i / 8.0f);
        }
        else if (argc > 2 && (juce::String (argv[2]) == "fried" || juce::String (argv[2]) == "fried-flip")) // the Amp page on the FriedAmp
        {
            auto& hp = dynamic_cast<LondonProcessor&> (*proc);
            auto set = [&] (const char* id, float v) { if (auto* prm = hp.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            set ("amp_ch", (float) LondonProcessor::friedChannel);
            if (juce::String (argv[2]) == "fried-flip") // every FriedAmp control in another state
            {
                set ("fa_fat", 1); set ("fa_c45", 1); set ("fa_mode", 2); set ("amp_bright", 1); set ("amp_boost", 1);
                const char* ids[6] = { "fa_gain", "fa_bass", "fa_mid", "fa_treble", "fa_presence", "fa_master" };
                for (int i = 0; i < 6; ++i) set (ids[i], 10.0f * (float) i / 5.0f);
            }
        }
        else if (argc > 2) // optional .nam file: show the Amp page in NAM mode
        {
            auto& hp = dynamic_cast<LondonProcessor&> (*proc);
            const auto err = hp.loadNamModel (juce::File (juce::String (argv[2])));
            std::cout << "NAM load: " << (err.isEmpty() ? juce::String ("ok") : err) << "\n";
            if (auto* prm = hp.apvts.getParameter ("amp_ch")) prm->setValueNotifyingHost (prm->convertTo0to1 (3));
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        std::function<juce::TextButton* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& t) -> juce::TextButton* {
            for (auto* ch : c.getChildren()) {
                if (auto* tb = dynamic_cast<juce::TextButton*> (ch); tb && tb->getButtonText() == t) return tb;
                if (auto* r = find (*ch, t)) return r; }
            return nullptr; };
        const char* pages[] = { "Pre FX", "Amp", "Cab", "Post FX", "Crazy" };
        for (int page = 0; page < 5; ++page) {
            if (auto* tb = find (*ed, pages[page])) { tb->setToggleState (true, juce::dontSendNotification); tb->onClick(); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = juce::File (argv[1]).getChildFile ("ui" + juce::String (page) + ".png"); f.deleteFile();
            juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        }
    }
    std::cout << (ok ? "ALL OK" : "FAILED") << std::endl;
    return ok ? 0 : 1;
}
