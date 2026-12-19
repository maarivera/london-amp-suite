#include "PluginEditor.h"
#include "UI/Evenflow.h"
#include "UI/FriedAmp.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

using namespace juce;
using namespace london;
using namespace london::ui;
using london::paint::KnobStyle;

namespace
{
#if JucePlugin_Build_Standalone
juce::StandalonePluginHolder* holder() { return juce::StandalonePluginHolder::getInstance(); }
bool isStandalone()          { return holder() != nullptr; }
void openAudioSettings()     { if (auto* h = holder()) h->showAudioSettingsDialog(); }
void unmuteStandaloneInput() { if (auto* h = holder()) h->getMuteInputValue().setValue (false); }
#else
bool isStandalone()          { return false; }
void openAudioSettings()     {}
void unmuteStandaloneInput() {}
#endif

void drawCard (Graphics& g, Rectangle<float> r, float radius = 16.0f)
{
    theme::softShadow (g, r, radius, 10.0f, 0.12f);
    g.setColour (theme::panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (theme::line.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

void sectionLabel (Graphics& g, const String& s, Rectangle<int> r, Justification j = Justification::centredLeft)
{
    g.setColour (theme::inkSoft);
    g.setFont (theme::font (11.5f, true));
    g.drawText (s.toUpperCase(), r, j);
}

}

//==============================================================================
/** A pedal from the reference artwork with live knobs, lamp, LED, footswitch and toggle. */
struct PedalSpec
{
    const skin::Pedal* layout;
    const char* image;
    const char* prefix;
    const char* onParam;
    std::vector<const char*> knobs;
    const char* toggle = nullptr;
    const char* combo = nullptr;
};

class SkinPedal : public skin::Surface
{
public:
    SkinPedal (APVTS& s, PedalSpec p)
        : skin::Surface (skin::image (p.image), p.layout->width, p.layout->height), spec (std::move (p)),
          jewel (s, spec.onParam, spec.layout->jewel, String (spec.prefix) + "_jewel", false),
          led (s, spec.onParam, spec.layout->led, String (spec.prefix) + "_led", false),
          stomp (s, spec.onParam, spec.layout->footswitch)
    {
        for (size_t i = 0; i < spec.knobs.size() && (int) i < spec.layout->numKnobs; ++i)
            addAndMakeVisible (knobs.add (new skin::Knob (s, spec.knobs[i], spec.layout->knobs[i])));
        for (auto* c : std::initializer_list<Component*> { &jewel, &led, &stomp }) addAndMakeVisible (c);
        if (spec.toggle != nullptr && spec.layout->hasToggle)
            addAndMakeVisible (*(toggle = std::make_unique<skin::LeverSwitch> (s, spec.toggle, spec.layout->toggle, String (spec.prefix) + "_toggle")));
        if (spec.combo != nullptr && spec.layout->hasCombo)
            addAndMakeVisible (*(combo = std::make_unique<skin::ArtChoice> (s, spec.combo, spec.layout->comboText, spec.layout->comboTextColour)));
    }

    void resized() override
    {
        const float s = scale();
        for (auto* k : knobs) k->place (s);
        jewel.place (s); led.place (s); stomp.place (s);
        if (toggle) toggle->place (s);
        if (combo) combo->place (spec.layout->combo, s);
    }

private:
    PedalSpec spec;
    OwnedArray<skin::Knob> knobs;
    skin::Lamp jewel, led;
    skin::Stomp stomp;
    std::unique_ptr<skin::LeverSwitch> toggle;
    std::unique_ptr<skin::ArtChoice> combo;
};

/** Lays pedals out side by side at their native aspect ratio, as large as the page allows. */
static void layoutPedals (Rectangle<int> area, std::initializer_list<SkinPedal*> pedals, int gap)
{
    const int n = (int) pedals.size();
    const float aspect = (*pedals.begin())->aspect();
    int h = area.getHeight();
    int w = (int) (h * aspect);
    if (w * n + gap * (n - 1) > area.getWidth()) { w = (area.getWidth() - gap * (n - 1)) / n; h = (int) (w / aspect); }
    auto row = area.withSizeKeepingCentre (w * n + gap * (n - 1), h);
    for (auto* p : pedals) { p->setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap); }
}

//==============================================================================
class PrePage : public Component
{
public:
    explicit PrePage (APVTS& s)
        : comp  (s, { &skin::comp,  "pedal_comp_png",  "comp",  "comp_on", { "comp_sustain", "comp_tilt", "comp_mix", "comp_level" } }),
          drive (s, { &skin::drive, "pedal_drive_png", "drive", "od_on",   { "od_drive", "od_tone", "od_mid", "od_level" }, "od_clip" }),
          fuzz  (s, { &skin::fuzz,  "pedal_fuzz_png",  "fuzz",  "fz_on",   { "fz_fuzz", "fz_tone", "fz_level" }, "fz_bias" }),
          mod   (s, { &skin::mod,   "pedal_mod_png",   "mod",   "mod_on",  { "mod_rate", "mod_depth", "mod_mix" }, "mod_wave", "mod_type" })
    {
        for (auto* c : { &comp, &drive, &fuzz, &mod }) addAndMakeVisible (c);
    }
    void resized() override { layoutPedals (getLocalBounds().reduced (12, 2), { &comp, &drive, &fuzz, &mod }, 12); }
private:
    SkinPedal comp, drive, fuzz, mod;
};

//==============================================================================
/** Output routing: Stereo / Wet-Dry-Wet / Dry-Wet split, with dry and wet levels. */
class RoutingBar : public Component, private Timer
{
public:
    explicit RoutingBar (LondonProcessor& p)
        : proc (p), mode (p.apvts, "rt_mode"),
          dry (p.apvts, "rt_dry", "Dry", Colour (0xff8a7a62), KnobStyle::Small, theme::inkSoft),
          wet (p.apvts, "rt_wet", "Wet", Colour (0xff8a7a62), KnobStyle::Small, theme::inkSoft),
          modeAttach (*p.apvts.getParameter ("rt_mode"), [this] (float) { repaint(); })
    {
        for (auto* c : std::initializer_list<Component*> { &mode, &dry, &wet }) addAndMakeVisible (c);
        mode.setTooltip ("Wet/Dry/Wet: outputs 1/2 carry only the effects, output 3 (and 4) the dry amp + cab");
        startTimerHz (2);
    }

    void paint (Graphics& g) override
    {
        drawCard (g, getLocalBounds().toFloat().reduced (1.0f), 14.0f);
        sectionLabel (g, "Output routing", titleArea);
        g.setColour (theme::ink);
        g.setFont (theme::font (12.5f));
        g.drawFittedText (description(), textArea, Justification::centredLeft, 3);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 8);
        auto left = r.removeFromLeft (190);
        titleArea = left.removeFromTop (left.getHeight() / 2).withTrimmedTop (4);
        mode.setBounds (left.withSizeKeepingCentre (left.getWidth(), 30).translated (0, -4));
        r.removeFromLeft (16);
        wet.setBounds (r.removeFromRight (72));
        dry.setBounds (r.removeFromRight (72));
        r.removeFromRight (12);
        textArea = r;
    }

private:
    String description() const
    {
        switch ((int) proc.apvts.getRawParameterValue ("rt_mode")->load())
        {
            case LondonProcessor::routeWdw:
                return outs >= 3 ? String ("Outputs 1/2: effects only (stereo wet).  Output 3") + (outs >= 4 ? " + 4" : "") + ": dry amp + cab."
                                 : String ("Effects only on the sides, dry amp + cab in the centre. For a separate dry speaker, "
                                           "turn on outputs 3/4 in Audio Settings (it then goes to output 3).");
            case LondonProcessor::routeSplit:
                return "Output 1: dry amp + cab.  Output 2: effects only (mono). For a two-amp / two-speaker rig.";
            default:
                return "Dry amp and effects mixed together on outputs 1/2.";
        }
    }

    void timerCallback() override
    {
        const int n = proc.getTotalNumOutputChannels();
        if (n != outs) { outs = n; repaint(); }
    }

    LondonProcessor& proc;
    Choice mode;
    Knob dry, wet;
    ParameterAttachment modeAttach;
    Rectangle<int> titleArea, textArea;
    int outs = 2;
};

//==============================================================================
class PostPage : public Component
{
public:
    explicit PostPage (LondonProcessor& p)
        : dbl  (p.apvts, { &skin::doubler, "pedal_doubler_png", "doubler", "dbl_on", { "dbl_width", "dbl_mix", "dbl_spread", "dbl_tone" } }),
          echo (p.apvts, { &skin::echo, "pedal_echo_png", "echo", "dly_on", { "dly_time", "dly_fb", "dly_mix", "dly_tone" }, "dly_pp" }),
          verb (p.apvts, { &skin::reverb, "pedal_reverb_png", "reverb", "rev_on", { "rev_size", "rev_damp", "rev_mix" }, "rev_tone", "rev_type" }),
          routing (p)
    {
        for (auto* c : std::initializer_list<Component*> { &dbl, &echo, &verb, &routing }) addAndMakeVisible (c);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 2);
        routing.setBounds (r.removeFromBottom (84).withSizeKeepingCentre (jmin (r.getWidth(), 900), 84));
        r.removeFromBottom (10);
        layoutPedals (r, { &dbl, &echo, &verb }, 28);
    }
private:
    SkinPedal dbl, echo, verb;
    RoutingBar routing;
};

//==============================================================================
/** Crazy effects. First up: Evenflow, the multi-algorithm pitch pedal. */
class CrazyPage : public Component
{
public:
    explicit CrazyPage (APVTS& s) : evenflow (s) { addAndMakeVisible (evenflow); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 2);
        int h = r.getHeight(), w = (int) (h * evenflow.aspect());
        if (w > r.getWidth()) { w = r.getWidth(); h = (int) (w / evenflow.aspect()); }
        evenflow.setBounds (r.withSizeKeepingCentre (w, h));
    }
private:
    EvenflowPedal evenflow;
};

//==============================================================================
/** The amp head from the reference artwork. */
class AmpHead : public skin::Surface
{
public:
    explicit AmpHead (LondonProcessor& p)
        : skin::Surface (skin::image ("amp_png"), skin::amp::width, skin::amp::height),
          bright (p.apvts, "amp_bright", skin::amp::bright, "amp_bright"),
          boost (p.apvts, "amp_boost", skin::amp::boost, "amp_boost", true),
          vuIn (p.inputRms, skin::amp::vu[0]), vuOut (p.outputRms, skin::amp::vu[1])
    {
        const char* keys[6] = { "gain", "bass", "mid", "treble", "presence", "master" };
        const char* namIds[6] = { "nam_in", "nam_bass", "nam_mid", "nam_treble", "nam_presence", "nam_out" };
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 6; ++k)
                addChildComponent (knobs[c][k] = owned.add (new skin::Knob (p.apvts, c < 3 ? "a" + String (c) + "_" + keys[k] : String (namIds[k]),
                                                                            skin::amp::knobs[k])));
        for (int c = 0; c < numChannels; ++c)
        {
            auto* b = pills.add (new skin::Pill (channelNames[c]));
            b->onClick = [this, c] { if (onChannel) onChannel (c); };
            addAndMakeVisible (b);
        }
        for (auto* c : std::initializer_list<Component*> { &bright, &boost, &vuIn, &vuOut }) addAndMakeVisible (c);
    }

    static constexpr int numChannels = 5;
    static constexpr const char* channelNames[numChannels] = { "Glass", "Velvet", "Lead", "NAM", "FriedAmp" };

    std::function<void (int)> onChannel;

    void setChannel (int ch)
    {
        for (int c = 0; c < numChannels; ++c) pills[c]->setToggleState (c == ch, dontSendNotification);
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 6; ++k) knobs[c][k]->setVisible (c == ch);
        repaint();
    }

    /** Native rectangle of channel pill c: five pills share the brass plate that the artwork's four were sized for. */
    static Rectangle<float> pillRect (int c)
    {
        const auto first = skin::amp::pills[0], last = skin::amp::pills[3];
        const float h = 17.5f, step = (last.getBottom() - first.getY() - h) / (float) (numChannels - 1);
        return { first.getX(), first.getY() - 1.0f + step * (float) c, first.getWidth(), h };
    }

    void resized() override
    {
        const float s = scale();
        for (auto* k : owned) k->place (s);
        bright.place (s); boost.place (s); vuIn.place (s); vuOut.place (s);
        for (int c = 0; c < numChannels; ++c) pills[c]->setBounds (map (pillRect (c)));
    }

private:
    skin::Knob* knobs[4][6] {};
    OwnedArray<skin::Knob> owned;
    OwnedArray<skin::Pill> pills;
    skin::LeverSwitch bright;
    skin::Lamp boost;
    skin::VuNeedle vuIn, vuOut;
};

//==============================================================================
/** The graphic EQ panel from the reference artwork: faders, cut knobs and the on/off lamp are live. */
class EqPanel : public skin::Surface
{
public:
    explicit EqPanel (APVTS& s)
        : skin::Surface (skin::image ("eq_png"), skin::eq::width, skin::eq::height),
          lamp (s, "eq_on", skin::eq::lamp, "eq_lamp", true),
          lowCut (s, "eq_hpf", skin::eq::cuts[0]), highCut (s, "eq_lpf", skin::eq::cuts[1])
    {
        thumb.set (skin::image ("eq_thumb_png"));
        for (int i = 0; i < 9; ++i)
        {
            auto* f = strips.add (new skin::FaderStrip (s, "eq_b" + String (i)));
            f->pixelsPerFullRange = [this] { return 2.0f * skin::eq::travel * scale(); };
            f->onJump = [this, i] (float y) {
                const float yNative = (strips[i]->getY() + y) / scale();
                if (std::abs (yNative - thumbY (i)) <= skin::eq::thumbH * 0.6f) return -1.0f; // grabbed the thumb itself
                return jlimit (0.0f, 1.0f, 0.5f + (skin::eq::zeroY - yNative) / (2.0f * skin::eq::travel));
            };
            f->setTooltip ("Drag, scroll or double-click to reset (shift for fine)");
            addAndMakeVisible (f);
        }
        for (auto* c : std::initializer_list<Component*> { &lamp, &lowCut, &highCut }) addAndMakeVisible (c);
    }

    /** Thumb centre in native pixels. */
    float thumbY (int i) const { return skin::eq::zeroY - (strips[i]->value01() * 2.0f - 1.0f) * skin::eq::travel; }

    void paint (Graphics& g) override
    {
        skin::Surface::paint (g);
        g.addTransform (AffineTransform::scale (scale()));
        // the curve through the fader thumbs, as painted on the artwork
        Path curve;
        for (int i = 0; i < 9; ++i)
        {
            const Point<float> pt (skin::eq::tracks[i], thumbY (i) + skin::eq::lineOffset);
            if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
        }
        g.setColour (skin::eq::lineColour.withAlpha (0.85f));
        g.strokePath (curve, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        for (int i = 0; i < 9; ++i)
        {
            const auto r = Rectangle<float> (skin::eq::thumbW, skin::eq::thumbH).withCentre ({ skin::eq::tracks[i], thumbY (i) });
            g.setColour (Colours::black.withAlpha (0.16f));
            g.fillRoundedRectangle (r.reduced (2.0f, 1.0f).translated (0.5f, 3.0f), 8.0f);
            g.setColour (Colours::black.withAlpha (0.08f));
            g.fillRoundedRectangle (r.reduced (0.5f).translated (1.0f, 5.0f), 9.0f);
            thumb.draw (g, r);
        }
    }

    void resized() override
    {
        const float s = scale();
        for (int i = 0; i < 9; ++i)
            strips[i]->setBounds (map (Rectangle<float> (skin::eq::thumbW + 16.0f, 2.0f * skin::eq::travel + skin::eq::thumbH + 8.0f)
                                           .withCentre ({ skin::eq::tracks[i], skin::eq::zeroY })));
        lamp.place (s); lowCut.place (s); highCut.place (s);
    }

private:
    skin::Sharp thumb;
    OwnedArray<skin::FaderStrip> strips;
    skin::Lamp lamp;
    skin::Knob lowCut, highCut;
};

//==============================================================================
class AmpPage : public Component, public FileDragAndDropTarget, private Timer
{
public:
    explicit AmpPage (LondonProcessor& p)
        : proc (p), state (p.apvts), head (p), fried (p.apvts, p.inputRms, p.outputRms, StringArray (AmpHead::channelNames, AmpHead::numChannels)), eq (p.apvts),
          chAttach (*p.apvts.getParameter ("amp_ch"), [this] (float v) { setChannel ((int) v); })
    {
        auto& s = state;
        addAndMakeVisible (head);
        addChildComponent (fried);
        addAndMakeVisible (eq);
        head.onChannel = [this] (int c) { chAttach.setValueAsCompleteGesture ((float) c); };
        fried.onChannel = head.onChannel;

        normBtn.setClickingTogglesState (true);
        normAttach = std::make_unique<APVTS::ButtonAttachment> (s, "nam_norm", normBtn);
        normBtn.setTooltip ("Level-match captures using the loudness stored in the .nam file");
        loadNam.onClick = [this] { chooseNam(); };
        clearNam.onClick = [this] { proc.clearNamModel(); updateNamInfo(); };
        namInfo.setJustificationType (Justification::centredRight);
        namInfo.setInterceptsMouseClicks (false, false);
        for (auto* c : std::initializer_list<Component*> { &namInfo, &normBtn, &loadNam, &clearNam }) addChildComponent (c);
        chAttach.sendInitialUpdate();
        startTimerHz (4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 2);
        const int gap = 10;
        // every amp head has the same native size, so they all share one box
        jassert (approximatelyEqual (fried.aspect(), head.aspect()));
        float w = (float) r.getWidth();
        const float total = w / head.aspect() + w / eq.aspect() + (float) gap;
        if (total > (float) r.getHeight()) w *= ((float) r.getHeight() - gap) / (total - gap);
        const int iw = (int) w;
        auto col = r.withSizeKeepingCentre (iw, r.getHeight());
        const auto headBounds = col.removeFromTop ((int) (w / head.aspect()));
        head.setBounds (headBounds);
        fried.setBounds (headBounds);
        col.removeFromTop (gap);
        eq.setBounds (col.removeFromTop ((int) (w / eq.aspect())));

        // NAM controls sit on the EQ panel's title row, right of the painted title
        auto row = eq.map (skin::eq::namRow).translated (eq.getX(), eq.getY());
        const int bh = jmin (26, row.getHeight());
        auto hb = row.withSizeKeepingCentre (row.getWidth(), bh);
        normBtn.setBounds (hb.removeFromRight (96)); hb.removeFromRight (8);
        clearNam.setBounds (hb.removeFromRight (64)); hb.removeFromRight (8);
        loadNam.setBounds (hb.removeFromRight (112)); hb.removeFromRight (12);
        namInfo.setBounds (hb);
    }

    bool isInterestedInFileDrag (const StringArray& files) override { return files.size() == 1 && files[0].endsWithIgnoreCase (".nam"); }
    void fileDragEnter (const StringArray&, int, int) override { dragOver = true; updateNamInfo(); }
    void fileDragExit (const StringArray&) override             { dragOver = false; updateNamInfo(); }
    void filesDropped (const StringArray& files, int, int) override { dragOver = false; loadNamFile (File (files[0])); }

private:
    void updateNamInfo()
    {
        const auto info = proc.getNam().getInfo();
        const bool loaded = proc.getNam().isLoaded();
        String line = dragOver ? String ("Drop to load the capture") : (loaded ? info.name : String ("No capture loaded - drag a .nam onto the amp"));
        if (loaded && ! dragOver)
        {
            line << "   " << info.architecture;
            if (info.modelRate > 0) line << "  |  " << String (info.modelRate / 1000.0, 1) << " kHz" << (info.resampling ? " (resampled)" : "");
        }
        namInfo.setColour (Label::textColourId, dragOver ? Colour (0xff2f7a55) : theme::ink);
        namInfo.setFont (theme::font (12.0f, loaded));
        if (namInfo.getText() != line) namInfo.setText (line, dontSendNotification);
    }

    void chooseNam()
    {
        chooser = std::make_unique<FileChooser> ("Load NAM capture", proc.getNam().getFile(), "*.nam");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) loadNamFile (f);
        });
    }

    void loadNamFile (const File& f)
    {
        const auto err = proc.loadNamModel (f);
        if (err.isNotEmpty())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "NAM capture", err);
        else
            chAttach.setValueAsCompleteGesture ((float) LondonProcessor::namChannel);
        updateNamInfo();
    }

    void timerCallback() override
    {
        if (current == LondonProcessor::namChannel) updateNamInfo();
    }

    void setChannel (int c)
    {
        current = jlimit (0, AmpHead::numChannels - 1, c);
        head.setChannel (current);
        const bool friedMode = current == LondonProcessor::friedChannel;
        head.setVisible (! friedMode);
        fried.setVisible (friedMode);
        fried.setChannel (current);
        const bool namMode = current == LondonProcessor::namChannel;
        for (auto* c2 : std::initializer_list<Component*> { &namInfo, &normBtn, &loadNam, &clearNam }) c2->setVisible (namMode);
        if (namMode) updateNamInfo();
    }

    LondonProcessor& proc;
    APVTS& state;
    AmpHead head;
    friedamp::Head fried;
    EqPanel eq;
    int current = 0;
    bool dragOver = false;
    ParameterAttachment chAttach;
    Label namInfo;
    TextButton normBtn { "Normalize" }, loadNam { "Load NAM..." }, clearNam { "Clear" };
    std::unique_ptr<APVTS::ButtonAttachment> normAttach;
    std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
/** Cabinet photo for the selected cab type, with a draggable microphone. */
class CabView : public skin::Surface
{
public:
    explicit CabView (APVTS& s)
        : skin::Surface (skin::image ("cab1x12_png"), skin::cab1x12.width, skin::cab1x12.height),
          posParam (s.getParameter ("cab_pos")), distParam (s.getParameter ("cab_dist")),
          posAttach (*posParam, [this] (float) { repaint(); }),
          distAttach (*distParam, [this] (float) { repaint(); }),
          typeAttach (*s.getParameter ("cab_type"), [this] (float v) { setType ((int) v); })
    {
        posAttach.sendInitialUpdate(); distAttach.sendInitialUpdate(); typeAttach.sendInitialUpdate();
        setMouseCursor (MouseCursor::CrosshairCursor);
    }

    void paint (Graphics& g) override
    {
        skin::Surface::paint (g);
        g.addTransform (AffineTransform::scale (scale()));
        const auto m = micPoint();
        const float r = 12.0f - 3.5f * distParam->getValue();
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillEllipse (Rectangle<float> (r * 2 + 6, r * 2 + 6).withCentre (m.translated (2.0f, 4.0f)));
        ColourGradient ring (Colour (0xfffbf8f3), m.x - r, m.y - r, Colour (0xffd9d2c8), m.x + r, m.y + r, false);
        g.setGradientFill (ring); g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (m));
        ColourGradient dot (Colour (0xfff2846a), m.x - r * 0.3f, m.y - r * 0.3f, Colour (0xffd9573d), m.x + r * 0.4f, m.y + r * 0.4f, false);
        g.setGradientFill (dot); g.fillEllipse (Rectangle<float> (r * 1.05f, r * 1.05f).withCentre (m));
        g.setColour (Colours::black.withAlpha (0.25f)); g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (m), 0.8f);
    }

    void mouseDown (const MouseEvent& e) override { posParam->beginChangeGesture(); distParam->beginChangeGesture(); mouseDrag (e); }
    void mouseDrag (const MouseEvent& e) override
    {
        const auto p = e.position / scale();
        const auto c = cab->speaker; const float R = cab->speakerRadius * 0.85f;
        posParam->setValueNotifyingHost (jlimit (0.0f, 1.0f, (p.x - c.x) / R));
        distParam->setValueNotifyingHost (jlimit (0.0f, 1.0f, (p.y - (c.y - R)) / (2 * R)));
    }
    void mouseUp (const MouseEvent&) override { posParam->endChangeGesture(); distParam->endChangeGesture(); }

private:
    void setType (int t)
    {
        const skin::Cab* cabs[3] = { &skin::cab1x12, &skin::cab2x12, &skin::cab4x12 };
        const char* imgs[3] = { "cab1x12_png", "cab2x12_png", "cab4x12_png" };
        t = jlimit (0, 2, t);
        cab = cabs[t];
        setImage (skin::image (imgs[t]));
    }

    Point<float> micPoint() const
    {
        const auto c = cab->speaker; const float R = cab->speakerRadius * 0.85f;
        return { c.x + posParam->getValue() * R, c.y - R + distParam->getValue() * 2 * R };
    }

    RangedAudioParameter* posParam;
    RangedAudioParameter* distParam;
    ParameterAttachment posAttach, distAttach, typeAttach;
    const skin::Cab* cab = &skin::cab1x12;
};

/** The IR as a level-over-time picture: the part the Length knob keeps is coloured, the cut part is greyed,
    and the Delay knob shows as an empty lead-in. */
class IrWave : public Component
{
public:
    IrWave (LondonProcessor& p, int slotIndex) : proc (p), slot (slotIndex)
    {
        lengthParam = p.apvts.getRawParameterValue (LondonProcessor::irParam (slot, "length"));
        delayParam  = p.apvts.getRawParameterValue (LondonProcessor::irParam (slot, "delay"));
        setInterceptsMouseClicks (false, false);
    }

    /** Repaints only when something it draws has changed. */
    void refresh()
    {
        const auto key = proc.getImpulseFile (slot).getFullPathName() + "|" + String (lengthParam->load()) + "|" + String (delayParam->load());
        if (key != lastKey) { lastKey = key; repaint(); }
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::bgDeep.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 8.0f);
        const auto& ir = proc.getImpulseRaw (slot);
        if (ir.getNumSamples() == 0 || ! proc.isImpulseLoaded (slot))
        {
            g.setColour (theme::inkSoft);
            g.setFont (theme::font (12.5f));
            g.drawText ("No IR - drop a .wav here or click Load", r, Justification::centred);
            return;
        }

        const double rate = proc.getImpulseRate (slot);
        const int rawLen = ir.getNumSamples();
        const int keep = jlimit (1, rawLen, (int) std::round (lengthParam->load() * 0.001 * rate));
        const int delay = (int) std::round (delayParam->load() * 0.001 * rate);
        const int total = jmax (delay + rawLen, (int) (0.02 * rate));
        auto plot = r.reduced (8.0f, 6.0f);
        plot.removeFromBottom (14.0f);
        const float* d = ir.getReadPointer (0);
        const float peak = jmax (1.0e-9f, ir.getMagnitude (0, 0, rawLen));

        // per pixel column: peak level in dB (-60 .. 0) relative to the IR's peak
        const int cols = jmax (1, (int) plot.getWidth());
        Path kept, cut;
        for (auto* path : { &kept, &cut }) path->startNewSubPath (plot.getX(), plot.getBottom());
        for (int c = 0; c < cols; ++c)
        {
            const int a = (int) ((int64) c * total / cols), b = jmax (a + 1, (int) ((int64) (c + 1) * total / cols));
            float m = 0;
            for (int i = jmax (a, delay); i < jmin (b, delay + rawLen); ++i) m = jmax (m, std::abs (d[i - delay]));
            const float db = Decibels::gainToDecibels (m / peak, -60.0f);
            const float y = plot.getBottom() - plot.getHeight() * (db + 60.0f) / 60.0f;
            const float x = plot.getX() + (float) c;
            const bool inKeep = a < delay + keep;
            (inKeep ? kept : cut).lineTo (x, y);
            (inKeep ? cut : kept).lineTo (x, plot.getBottom());
        }
        for (auto* path : { &kept, &cut }) { path->lineTo (plot.getRight(), plot.getBottom()); path->closeSubPath(); }
        g.setColour (theme::line.darker (0.15f)); g.fillPath (cut);
        g.setColour (accent.withAlpha (0.85f));   g.fillPath (kept);

        // length marker
        const float xs = plot.getX() + plot.getWidth() * (float) (delay + keep) / (float) total;
        if (keep < rawLen)
        {
            g.setColour (theme::coral);
            g.fillRect (Rectangle<float> (xs - 0.75f, plot.getY(), 1.5f, plot.getHeight()));
        }
        g.setColour (theme::inkSoft);
        g.setFont (theme::font (11.0f));
        auto foot = r.reduced (10.0f, 4.0f).removeFromBottom (14.0f);
        g.drawText (String (rawLen * 1000.0 / rate, 1) + " ms file  |  " + String (rate / 1000.0, 1) + " kHz", foot, Justification::centredLeft);
        g.drawText ("playing " + String (keep * 1000.0 / rate, 1) + " ms" + (delay > 0 ? "  +" + String (delay * 1000.0 / rate, 2) + " ms delay" : String()),
                    foot, Justification::centredRight);
    }

    Colour accent { 0xffc9a35a };

private:
    LondonProcessor& proc;
    int slot;
    std::atomic<float>* lengthParam;
    std::atomic<float>* delayParam;
    String lastKey;
};

/** One IR slot: pick a file (folder list, prev / next, browse, drag & drop) and shape it. */
class IrSlotPanel : public Component, public FileDragAndDropTarget
{
public:
    IrSlotPanel (LondonProcessor& p, int slotIndex)
        : proc (p), slot (slotIndex), wave (p, slotIndex),
          level   (p.apvts, LondonProcessor::irParam (slot, "level"),   "Level",    accentFor (slotIndex), KnobStyle::Small, theme::inkSoft),
          lowCut  (p.apvts, LondonProcessor::irParam (slot, "lowcut"),  "Low Cut",  accentFor (slotIndex), KnobStyle::Small, theme::inkSoft),
          highCut (p.apvts, LondonProcessor::irParam (slot, "highcut"), "High Cut", accentFor (slotIndex), KnobStyle::Small, theme::inkSoft),
          length  (p.apvts, LondonProcessor::irParam (slot, "length"),  "Length",   accentFor (slotIndex), KnobStyle::Small, theme::inkSoft),
          delay   (p.apvts, LondonProcessor::irParam (slot, "delay"),   "Delay",    accentFor (slotIndex), KnobStyle::Small, theme::inkSoft)
    {
        wave.accent = accentFor (slotIndex);
        for (auto* c : std::initializer_list<Component*> { &wave, &fileBtn, &prevBtn, &nextBtn, &loadBtn, &clearBtn, &invertBtn,
                                                            &level, &lowCut, &highCut, &length, &delay })
            addAndMakeVisible (c);
        fileBtn.onClick = [this] { showFileMenu(); };
        prevBtn.onClick = [this] { stepFile (-1); };
        nextBtn.onClick = [this] { stepFile (+1); };
        loadBtn.onClick = [this] { browse(); };
        clearBtn.onClick = [this] { proc.clearImpulseResponse (slot); refresh(); };
        fileBtn.setTooltip ("Choose an IR from this folder");
        prevBtn.setTooltip ("Previous IR in the folder");
        nextBtn.setTooltip ("Next IR in the folder");
        length.slider.setTooltip ("Shorter IRs sound tighter and less roomy");
        delay.slider.setTooltip ("Pushes this IR back in time: line up two IRs, or create comb-filter mic blends");
        invertBtn.setTooltip ("Flip the polarity of this IR (fixes thin, out-of-phase blends)");
        invertBtn.setClickingTogglesState (true);
        invertAttach = std::make_unique<APVTS::ButtonAttachment> (p.apvts, LondonProcessor::irParam (slot, "invert"), invertBtn);
        refresh();
    }

    static Colour accentFor (int s) { return s == 0 ? Colour (0xffc9a35a) : Colour (0xff7fa7a0); }

    std::function<void()> onLoaded;
    std::function<File()> fallbackFolder;

    void refresh()
    {
        const auto name = proc.getImpulseName (slot);
        fileBtn.setButtonText (name.isEmpty() ? String ("Choose IR...") : name);
        const bool loaded = proc.isImpulseLoaded (slot);
        for (auto* c : std::initializer_list<Component*> { &prevBtn, &nextBtn, &clearBtn })
            c->setEnabled (loaded);
        wave.refresh();
    }

    /** Folder of this slot's own IR, or File() when it has none. */
    File ownFolder() const
    {
        const auto f = proc.getImpulseFile (slot);
        return f != File() ? f.getParentDirectory() : File();
    }

    /** Where to browse: this slot's folder, else the other slot's, else the last folder an IR came from. */
    File folder() const
    {
        if (auto d = ownFolder(); d != File()) return d;
        if (fallbackFolder) if (auto d = fallbackFolder(); d != File()) return d;
        return lastFolder();
    }

    void paint (Graphics& g) override
    {
        drawCard (g, getLocalBounds().toFloat().reduced (1.0f), 14.0f);
        // slot badge
        auto b = badge.toFloat();
        g.setColour (accentFor (slot)); g.fillEllipse (b);
        g.setColour (Colours::white);
        g.setFont (theme::serif (17.0f, false, true));
        g.drawText (slot == 0 ? "A" : "B", b, Justification::centred);
        if (dragOver)
        {
            g.setColour (Colour (0xff2f7a55).withAlpha (0.6f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 12.0f, 2.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        auto head = r.removeFromTop (30);
        badge = head.removeFromLeft (30).reduced (2);
        head.removeFromLeft (10);
        clearBtn.setBounds (head.removeFromRight (60)); head.removeFromRight (6);
        loadBtn.setBounds (head.removeFromRight (84)); head.removeFromRight (10);
        nextBtn.setBounds (head.removeFromRight (32)); head.removeFromRight (4);
        prevBtn.setBounds (head.removeFromRight (32)); head.removeFromRight (8);
        fileBtn.setBounds (head);
        r.removeFromTop (8);

        auto knobs = r.removeFromBottom (jmin (84, r.getHeight() / 2));
        r.removeFromBottom (6);
        wave.setBounds (r);
        const int kw = knobs.getWidth() / 6;
        for (auto* k : { &level, &lowCut, &highCut, &length, &delay }) k->setBounds (knobs.removeFromLeft (kw).reduced (4, 0));
        invertBtn.setBounds (knobs.withSizeKeepingCentre (jmin (knobs.getWidth() - 8, 88), 28));
    }

    bool isInterestedInFileDrag (const StringArray& files) override
    {
        return files.size() == 1 && (files[0].endsWithIgnoreCase (".wav") || files[0].endsWithIgnoreCase (".aif") || files[0].endsWithIgnoreCase (".aiff"));
    }
    void fileDragEnter (const StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const StringArray&) override             { dragOver = false; repaint(); }
    void filesDropped (const StringArray& files, int, int) override { dragOver = false; load (File (files[0])); }

private:
    static File& lastFolder() { static File dir; return dir; }

    void load (const File& f)
    {
        lastFolder() = f.getParentDirectory();
        if (! proc.loadImpulseResponse (f, slot))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Impulse response", "Could not read " + f.getFileName());
        else if (onLoaded)
            onLoaded();
        refresh();
        repaint();
    }

    void stepFile (int d)
    {
        const auto files = LondonProcessor::irFilesInFolder (folder());
        if (files.isEmpty()) return;
        const int cur = files.indexOf (proc.getImpulseFile (slot));
        const int next = cur < 0 ? 0 : ((cur + d) % files.size() + files.size()) % files.size();
        load (files[next]);
    }

    void showFileMenu()
    {
        const auto files = LondonProcessor::irFilesInFolder (folder());
        const auto current = proc.getImpulseFile (slot);
        PopupMenu m;
        if (files.isEmpty())
            m.addItem (-1, "No IRs in this folder yet", false);
        else
            m.addSectionHeader (folder().getFileName());
        for (int i = 0; i < jmin (files.size(), 1000); ++i)
            m.addItem (i + 1, files[i].getFileNameWithoutExtension(), true, files[i] == current);
        m.addSeparator();
        m.addItem (100000, "Browse...");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&fileBtn).withMaximumNumColumns (3),
                         [this, files] (int id)
                         {
                             if (id == 100000) browse();
                             else if (id > 0 && id <= files.size()) load (files[id - 1]);
                         });
    }

    void browse()
    {
        chooser = std::make_unique<FileChooser> ("Load cabinet impulse response (slot " + String (slot == 0 ? "A" : "B") + ")",
                                                 folder(), "*.wav;*.aif;*.aiff");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) load (f);
        });
    }

    LondonProcessor& proc;
    int slot;
    IrWave wave;
    TextButton fileBtn, prevBtn { "<" }, nextBtn { ">" }, loadBtn { "Load..." }, clearBtn { "Clear" }, invertBtn { "Phase Inv" };
    Knob level, lowCut, highCut, length, delay;
    std::unique_ptr<APVTS::ButtonAttachment> invertAttach;
    std::unique_ptr<FileChooser> chooser;
    Rectangle<int> badge;
    bool dragOver = false;
};

class CabPage : public Component, private Timer
{
public:
    CabPage (LondonProcessor& p)
        : proc (p), view (p.apvts), type (p.apvts, "cab_type"), mic (p.apvts, "cab_mic"), mode (p.apvts, "cab_mode"),
          cabSwitch (p.apvts, "cab_on", "CAB ON/OFF"),
          pos (p.apvts, "cab_pos", "Position", Colour (0xff8a7a62), KnobStyle::Small, theme::inkSoft),
          dist (p.apvts, "cab_dist", "Distance", Colour (0xff8a7a62), KnobStyle::Small, theme::inkSoft),
          irMix (p.apvts, "ir_mix", "A / B Mix", Colour (0xff8a7a62), KnobStyle::Small, theme::inkSoft),
          slotA (p, 0), slotB (p, 1),
          typeAttach (*p.apvts.getParameter ("cab_type"), [this] (float) { repaint(); }),
          modeAttach (*p.apvts.getParameter ("cab_mode"), [this] (float v) { setMode (v > 0.5f); })
    {
        for (auto* c : std::initializer_list<Component*> { &view, &type, &mic, &mode, &cabSwitch, &pos, &dist })
            addAndMakeVisible (c);
        for (auto* c : std::initializer_list<Component*> { &slotA, &slotB, &irMix })
            addChildComponent (c);
        irMix.slider.setTooltip ("Blend between IR A and IR B (with only one loaded, it plays on its own)");
        for (auto* s : { &slotA, &slotB })
        {
            // loading an IR switches the cab to the IR source
            s->onLoaded = [this] { if (auto* prm = proc.apvts.getParameter ("cab_mode")) prm->setValueNotifyingHost (1.0f); repaint(); };
            s->fallbackFolder = [this, s] { return (s == &slotA ? slotB : slotA).ownFolder(); }; // own only: no ping-pong
        }
        modeAttach.sendInitialUpdate();
        startTimerHz (8);
    }

    void paint (Graphics& g) override
    {
        drawCard (g, side.toFloat());
        auto r = side.reduced (24, 18);
        g.setColour (theme::ink);
        g.setFont (theme::serif (27.0f, true));
        g.drawText ("Cabinet", r.removeFromTop (32), Justification::centredLeft);
        const char* sub[3] = { "1x12 open back", "2x12 open back", "4x12 closed back" };
        sectionLabel (g, irMode ? String ("IR loader  /  A + B blend") : String (sub[jlimit (0, 2, (int) proc.apvts.getRawParameterValue ("cab_type")->load())]),
                      r.removeFromTop (16));
        sectionLabel (g, "Source", modeLabel);
        g.setColour (irMode ? theme::inkSoft.withAlpha (0.5f) : theme::inkSoft);
        g.setFont (theme::font (11.5f, true));
        g.drawText (String ("Cabinet").toUpperCase(), typeLabel, Justification::centredLeft);
        g.drawText (String ("Microphone").toUpperCase(), micLabel, Justification::centredLeft);

        g.setColour (theme::ink);
        g.setFont (theme::font (12.5f));
        String info;
        if (irMode)
        {
            const bool a = proc.isImpulseLoaded (0), b = proc.isImpulseLoaded (1);
            info = a && b ? "Blending IR A and IR B. Turn A / B Mix to move between them."
                 : a || b ? "Playing IR " + String (a ? "A" : "B") + ". Load a second IR to blend the two."
                          : "No IR loaded - the built-in cab plays until you load one.";
        }
        else
            info = "Drag the mic on the speaker. Switch Source to IR File to load your own cab IRs.";
        g.drawFittedText (info, infoLabel, Justification::topLeft, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 2);
        side = r.removeFromRight (330);
        r.removeFromRight (16);
        const int vh = jmin (r.getHeight(), (int) (r.getWidth() / view.aspect()));
        view.setBounds (r.withSizeKeepingCentre ((int) (vh * view.aspect()), vh));
        const int sh = (r.getHeight() - 10) / 2;
        slotA.setBounds (r.removeFromTop (sh)); r.removeFromTop (10);
        slotB.setBounds (r.removeFromTop (sh));

        auto s = side.reduced (24, 16);
        s.removeFromTop (54);
        modeLabel = s.removeFromTop (18); mode.setBounds (s.removeFromTop (32)); s.removeFromTop (8);
        typeLabel = s.removeFromTop (18); type.setBounds (s.removeFromTop (32)); s.removeFromTop (8);
        micLabel = s.removeFromTop (18); mic.setBounds (s.removeFromTop (32)); s.removeFromTop (12);
        infoLabel = s.removeFromTop (70);
        auto bottom = s.removeFromBottom (112);
        cabSwitch.setBounds (bottom.removeFromRight (90).withSizeKeepingCentre (84, 64));
        irMix.setBounds (bottom.removeFromLeft (110).reduced (4));
        pos.setBounds (irMix.getBounds());
        dist.setBounds (bottom.removeFromLeft (110).reduced (4));
    }

private:
    void setMode (bool ir)
    {
        irMode = ir;
        view.setVisible (! ir);
        for (auto* c : std::initializer_list<Component*> { &pos, &dist }) c->setVisible (! ir);
        for (auto* c : std::initializer_list<Component*> { &slotA, &slotB, &irMix }) c->setVisible (ir);
        type.setEnabled (! ir); mic.setEnabled (! ir);
        type.setAlpha (ir ? 0.45f : 1.0f); mic.setAlpha (ir ? 0.45f : 1.0f);
        repaint();
    }

    void timerCallback() override
    {
        // IRs can change behind the UI's back (preset / session load)
        slotA.refresh(); slotB.refresh();
        repaint (infoLabel);
    }

    LondonProcessor& proc;
    CabView view;
    Choice type, mic, mode;
    LedButton cabSwitch;
    Knob pos, dist, irMix;
    IrSlotPanel slotA, slotB;
    ParameterAttachment typeAttach, modeAttach;
    Rectangle<int> side, typeLabel, micLabel, modeLabel, infoLabel;
    bool irMode = false;
};

//==============================================================================
/** "BPM 120" chip: drag up/down or scroll to change, double-click to reset. */
class BpmBox : public Component
{
public:
    explicit BpmBox (APVTS& s) : param (s.getParameter ("met_bpm")), attach (*param, [this] (float) { repaint(); })
    {
        attach.sendInitialUpdate();
        setMouseCursor (MouseCursor::UpDownResizeCursor);
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        g.setColour (Colour (0xff3f352c)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (theme::cream.withAlpha (0.8f));
        g.setFont (theme::font (12.0f));
        g.drawText ("BPM  " + String (roundToInt (param->convertFrom0to1 (param->getValue()))), r, Justification::centred);
    }
    void mouseDown (const MouseEvent&) override { startBpm = param->convertFrom0to1 (param->getValue()); attach.beginGesture(); }
    void mouseDrag (const MouseEvent& e) override { attach.setValueAsPartOfGesture (jlimit (40.0f, 240.0f, std::round (startBpm - (float) e.getDistanceFromDragStartY() * 0.5f))); }
    void mouseUp (const MouseEvent&) override { attach.endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { attach.setValueAsCompleteGesture (120.0f); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        attach.setValueAsCompleteGesture (jlimit (40.0f, 240.0f, std::round (param->convertFrom0to1 (param->getValue()) + (w.deltaY > 0 ? 1.0f : -1.0f))));
    }
private:
    RangedAudioParameter* param;
    ParameterAttachment attach;
    float startBpm = 120;
};

//==============================================================================
class LondonEditor::Content : public Component, private Timer
{
public:
    explicit Content (LondonProcessor& p)
        : proc (p),
          inKnob (p.apvts, "in_gain", "Input", theme::ink),
          gateKnob (p.apvts, "gate_thresh", "Gate", theme::ink),
          outKnob (p.apvts, "out_gain", "Output", theme::ink),
          inMeter (p.inputPeak), outMeter (p.outputPeak),
          pre (p.apvts), ampPage (p), cab (p), post (p), crazy (p.apvts),
          tuner (p.tunerBuf.data(), LondonProcessor::tunerSize, p.tunerWrite, p.currentSampleRate, p.tunerReference),
          bpm (p.apvts)
    {
        for (auto* c : std::initializer_list<Component*> { &inKnob, &gateKnob, &outKnob, &inMeter, &outMeter, &presetBox,
                                                            &prevBtn, &nextBtn, &saveBtn, &loadBtn, &gateBtn, &tuner,
                                                            &metBtn, &bpm, &tapBtn })
            addAndMakeVisible (c);

        gateBtn.setClickingTogglesState (true);
        gateAttach = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "gate_on", gateBtn);

        for (auto* b : { &metBtn, &tapBtn }) b->getProperties().set ("darkChip", true);
        metBtn.setClickingTogglesState (true);
        metAttach = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "met_on", metBtn);
        tapBtn.onClick = [this] { tap(); };

        presetBox.addItemList (LondonProcessor::presetNames(), 1);
        presetBox.setSelectedId (p.getCurrentProgram() + 1, dontSendNotification);
        presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
        prevBtn.onClick = [this] { step (-1); };
        nextBtn.onClick = [this] { step (+1); };
        saveBtn.onClick = [this] { savePreset(); };
        loadBtn.onClick = [this] { loadPreset(); };

        const char* tabNames[5] = { "Pre FX", "Amp", "Cab", "Post FX", "Crazy" };
        Component* pages[5] = { &pre, &ampPage, &cab, &post, &crazy };
        for (int i = 0; i < 5; ++i)
        {
            auto* t = tabs.add (new TextButton (tabNames[i]));
            t->setRadioGroupId (1001);
            t->setClickingTogglesState (true);
            t->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (t);
            addChildComponent (pages[i]);
        }
        tabs[1]->setToggleState (true, dontSendNotification);
        showPage (1);

        if (isStandalone())
        {
            addAndMakeVisible (audioBtn);
            audioBtn.onClick = [] { openAudioSettings(); };
        }
        startTimerHz (2);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.drawImage (paper, getLocalBounds().toFloat());

        g.setColour (theme::panel); g.fillRect (header);
        g.setColour (theme::line); g.drawHorizontalLine (header.getBottom() - 1, 0, (float) getWidth());
        auto logo = header.withWidth (250).reduced (26, 0);
        g.setColour (theme::ink);
        g.setFont (theme::serif (34.0f, true));
        g.drawText ("London", logo.withTrimmedBottom (16), Justification::centredLeft);
        g.setColour (theme::inkSoft);
        g.setFont (theme::font (10.5f, true));
        g.drawText ("A M P   S U I T E", logo.withTrimmedTop (42), Justification::centredLeft);
        drawEmblem (g, { (float) logo.getX() + 132.0f, (float) header.getCentreY() - 10.0f });

        auto t = tabRow.toFloat();
        g.setColour (theme::line.darker (0.05f));
        g.fillRect (Rectangle<float> (t.getX() + 46, t.getCentreY() - 0.75f, t.getWidth() - 92, 1.5f));
        sectionLabel (g, "IN", tabRow.withWidth (40).translated (26, 0));
        sectionLabel (g, "OUT", tabRow.withTrimmedLeft (tabRow.getWidth() - 66).withWidth (40), Justification::centredRight);

        auto f = footer.toFloat();
        g.setColour (Colour (0xff2e2620)); g.fillRoundedRectangle (f, f.getHeight() * 0.5f);
        g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (f.reduced (0.5f), f.getHeight() * 0.5f, 1.0f);
        g.setColour (theme::cream.withAlpha (0.18f));
        for (int x : { divider1, divider2 }) g.drawVerticalLine (x, f.getY() + 10, f.getBottom() - 10);
        g.setColour (theme::cream.withAlpha (0.6f));
        g.setFont (theme::font (11.5f, true));
        g.drawText ("CPU  " + String (roundToInt (cpu * 100.0)) + "%", cpuArea, Justification::centred);
    }

    void resized() override
    {
        paper = paint::grain (getWidth(), getHeight(), 3, 0.02f, 0.05f, 0.0f);
        auto r = getLocalBounds();
        header = r.removeFromTop (84);
        footer = r.removeFromBottom (54).reduced (26, 8);
        tabRow = r.removeFromTop (54);
        for (auto* c : std::initializer_list<Component*> { &pre, &ampPage, &cab, &post, &crazy }) c->setBounds (r.withTrimmedBottom (4));

        auto f = footer.reduced (22, 5);
        cpuArea = f.removeFromRight (74);
        divider2 = f.getRight() - 4; f.removeFromRight (14);
        tapBtn.setBounds (f.removeFromRight (46).reduced (0, 3)); f.removeFromRight (8);
        bpm.setBounds (f.removeFromRight (78).reduced (0, 3)); f.removeFromRight (8);
        metBtn.setBounds (f.removeFromRight (96).reduced (0, 3)); f.removeFromRight (14);
        divider1 = f.getRight(); f.removeFromRight (14);
        tuner.setBounds (f);

        auto tabsArea = tabRow.withSizeKeepingCentre (135 * tabs.size(), 38);
        for (auto* tb : tabs) tb->setBounds (tabsArea.removeFromLeft (135).reduced (5, 0));

        auto h = header.reduced (20, 10);
        h.removeFromLeft (250);
        if (audioBtn.isVisible()) audioBtn.setBounds (h.removeFromRight (132).withSizeKeepingCentre (128, 36));
        h.removeFromRight (12);
        outMeter.setBounds (h.removeFromRight (8).reduced (0, 6));
        outKnob.setBounds (h.removeFromRight (72));
        h.removeFromRight (14);
        gateKnob.setBounds (h.removeFromRight (72));
        gateBtn.setBounds (h.removeFromRight (64).withSizeKeepingCentre (58, 28));
        h.removeFromRight (14);
        inMeter.setBounds (h.removeFromRight (8).reduced (0, 6));
        inKnob.setBounds (h.removeFromRight (72));
        h.removeFromRight (18);

        auto pr = h.withSizeKeepingCentre (jmin (h.getWidth(), 440), 36);
        loadBtn.setBounds (pr.removeFromRight (64)); pr.removeFromRight (6);
        saveBtn.setBounds (pr.removeFromRight (64)); pr.removeFromRight (10);
        prevBtn.setBounds (pr.removeFromLeft (36)); pr.removeFromLeft (6);
        nextBtn.setBounds (pr.removeFromRight (36)); pr.removeFromRight (6);
        presetBox.setBounds (pr);
    }

private:
    static void drawEmblem (Graphics& g, Point<float> c)
    {
        // small engraved leaf mark next to the logo
        for (int i = 0; i < 2; ++i)
        {
            Path leaf;
            leaf.startNewSubPath (0, 9);
            leaf.quadraticTo (-8, 0, 0, -9);
            leaf.quadraticTo (8, 0, 0, 9);
            leaf.closeSubPath();
            const auto tr = AffineTransform::rotation (i == 0 ? -0.35f : 0.55f).translated (c.x + (float) i * 7.0f, c.y + (float) i * 3.0f);
            g.setColour (theme::inkSoft.withAlpha (i == 0 ? 0.5f : 0.35f)); g.fillPath (leaf, tr);
        }
    }

    void timerCallback() override
    {
        cpu = proc.getCpuLoad();
        repaint (cpuArea);
    }

    void tap()
    {
        const double now = Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
        taps.push_back (now);
        if (taps.size() > 5) taps.erase (taps.begin());
        if (taps.size() >= 2)
        {
            const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
            if (auto* prm = proc.apvts.getParameter ("met_bpm"))
            {
                const float bpmVal = jlimit (40.0f, 240.0f, (float) (60000.0 / avg));
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 (std::round (bpmVal)));
                prm->endChangeGesture();
            }
        }
    }

    void showPage (int i)
    {
        Component* pages[5] = { &pre, &ampPage, &cab, &post, &crazy };
        for (int k = 0; k < 5; ++k) pages[k]->setVisible (k == i);
    }

    void step (int d)
    {
        const int n = proc.getNumPrograms();
        const int next = ((presetBox.getSelectedId() - 1 + d) % n + n) % n;
        presetBox.setSelectedId (next + 1, sendNotificationSync);
    }

    File presetDir() const
    {
        auto d = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("London Amp Suite").getChildFile ("Presets");
        d.createDirectory();
        return d;
    }

    void savePreset()
    {
        chooser = std::make_unique<FileChooser> ("Save preset", presetDir().getChildFile ("My Tone.london"), "*.london");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f == File()) return;
            f = f.withFileExtension ("london");
            MemoryBlock mb;
            proc.getStateInformation (mb);
            if (auto xml = AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
                xml->writeTo (f);
            presetBox.setText (f.getFileNameWithoutExtension(), dontSendNotification);
        });
    }

    void loadPreset()
    {
        chooser = std::make_unique<FileChooser> ("Load preset", presetDir(), "*.london");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (auto xml = parseXML (f))
            {
                MemoryBlock mb;
                AudioProcessor::copyXmlToBinary (*xml, mb);
                proc.setStateInformation (mb.getData(), (int) mb.getSize());
                presetBox.setText (f.getFileNameWithoutExtension(), dontSendNotification);
            }
        });
    }

    LondonProcessor& proc;
    Knob inKnob, gateKnob, outKnob;
    Meter inMeter, outMeter;
    TextButton gateBtn { "Gate" }, prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Save" }, loadBtn { "Load" }, audioBtn { "Audio Settings" };
    TextButton metBtn { "Metronome" }, tapBtn { "Tap" };
    std::unique_ptr<APVTS::ButtonAttachment> gateAttach, metAttach;
    ComboBox presetBox;
    OwnedArray<TextButton> tabs;
    PrePage pre; AmpPage ampPage; CabPage cab; PostPage post; CrazyPage crazy;
    TunerStrip tuner;
    BpmBox bpm;
    std::unique_ptr<FileChooser> chooser;
    Rectangle<int> header, tabRow, footer, cpuArea;
    int divider1 = 0, divider2 = 0;
    double cpu = 0;
    std::vector<double> taps;
    Image paper;
};

//==============================================================================
LondonEditor::LondonEditor (LondonProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    content->setSize (designW, designH);
    addAndMakeVisible (*content);

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) designW / designH);
    setResizeLimits (designW * 6 / 10, designH * 6 / 10, designW * 3 / 2, designH * 3 / 2);
    setSize (designW * 9 / 10, designH * 9 / 10);

    // A guitar rig needs its input: the standalone wrapper mutes input by default to avoid feedback.
    unmuteStandaloneInput();
}

LondonEditor::~LondonEditor() { setLookAndFeel (nullptr); }

void LondonEditor::paint (Graphics& g) { g.fillAll (theme::bg); }

void LondonEditor::resized()
{
    const float scale = (float) getWidth() / (float) designW;
    content->setTransform (AffineTransform::scale (scale));
}
