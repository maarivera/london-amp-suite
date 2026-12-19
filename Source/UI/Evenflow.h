#pragma once
// The "Evenflow" pitch pedal (Crazy page): photographic body (Resources/skin/pedal_evenflow.png, made by
// Tools/build_evenflow.py) with its screen, knobs, encoder, algorithm buttons, LEDs and footswitches live on top.
// All positions are in the artwork's 1x pixels (360 x 488).
#include "Skin.h"
#include "../DSP/Effects.h"

namespace london::ui
{
class EvenflowPedal : public skin::Surface, private juce::Timer
{
public:
    static constexpr float artW = 360.0f, artH = 488.0f;

    explicit EvenflowPedal (juce::AudioProcessorValueTreeState& s)
        : skin::Surface (skin::image ("pedal_evenflow_png"), artW, artH), state (s), art (skin::image ("pedal_evenflow_png"))
    {
        onP = s.getParameter ("hz_on"); algoP = s.getParameter ("hz_algo"); hotP = s.getParameter ("hz_hot");
        const char* ids[3] = { "hz_pitch", "hz_interval", "hz_mix" };
        for (int i = 0; i < 3; ++i)
        {
            auto* k = knobs.add (new HiddenKnob());
            k->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            k->setMouseCursor (juce::MouseCursor::PointingHandCursor);
            k->onValueChange = [this] { repaint(); };
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (s, ids[i], *k));
            if (auto* prm = s.getParameter (ids[i])) k->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
            addAndMakeVisible (k);
        }
        knobs[0]->setTooltip ("Detune: cents  |  Harmony: voice 1 interval  |  Octave: octave down  |  Shimmer: pitch of the repeats");
        knobs[1]->setTooltip ("Detune: delay  |  Harmony: voice 2 interval (centre = off)  |  Octave: octave up  |  Shimmer: decay");
        knobs[2]->setTooltip ("Dry / effect blend");
        startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        skin::Surface::paint (g);
        const float s = scale();
        g.addTransform (juce::AffineTransform::scale (s));

        const bool on = onP->getValue() > 0.5f, hot = hotP->getValue() > 0.5f;
        const int algo = algoIndex();

        drawScreen (g, algo, on, hot);

        // knobs: the photographed caps, rotated (their pointer is at 12 o'clock = mid value)
        for (int i = 0; i < 3; ++i)
            rotateCap (g, knobCentre (i), 21.0f, juce::degreesToRadians (270.0f * ((float) knobs[i]->valueToProportionOfLength (knobs[i]->getValue()) - 0.5f)));
        // the endless encoder turns a step per algorithm
        rotateCap (g, encoderCentre, 33.0f, juce::degreesToRadians (60.0f * (float) algo + encoderDrag));

        drawButtons (g, algo);
        drawLed (g, { 67.0f, 346.6f }, on, juce::Colour (0xff3fe06a), juce::Colour (0xfff1f0ec));
        drawLed (g, { 291.0f, 346.6f }, hot, juce::Colour (0xffff4a36), juce::Colour (0xffece9e4));
    }

    void resized() override
    {
        const float s = scale();
        for (int i = 0; i < 3; ++i)
        {
            const auto c = knobCentre (i);
            knobs[i]->setBounds ((juce::Rectangle<float> (48, 48).withCentre (c) * s).getSmallestIntegerContainer());
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position / scale();
        pressed = Hit::none;
        if (p.getDistanceFrom (encoderCentre) < 36.0f)                 { pressed = Hit::encoder; dragStartY = p.y; encoderMoved = false; }
        else if (p.getDistanceFrom (activeSwitch) < 30.0f)             { pressed = Hit::active; toggle (onP); }
        else if (p.getDistanceFrom (hotSwitch) < 30.0f)
        {
            // tap: latch on / off.  hold: momentary (off again on release)
            pressed = Hit::hot;
            hotWasOn = hotP->getValue() > 0.5f;
            pressTime = juce::Time::getMillisecondCounter();
            set (hotP, hotWasOn ? 0.0f : 1.0f);
        }
        else
            for (int b = 0; b < 4; ++b)
                if (buttonRect (b).contains (p)) { setAlgo (b); pressed = Hit::button; }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pressed != Hit::encoder) return;
        const float dy = dragStartY - e.position.y / scale();
        encoderDrag = dy * 2.0f;
        if (std::abs (dy) >= 18.0f)
        {
            setAlgo ((algoIndex() + (dy > 0 ? 1 : 3)) % 4);
            dragStartY = e.position.y / scale();
            encoderDrag = 0; encoderMoved = true;
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (pressed == Hit::encoder && ! encoderMoved) setAlgo ((algoIndex() + 1) % 4); // click = next algorithm
        if (pressed == Hit::hot && ! hotWasOn && juce::Time::getMillisecondCounter() - pressTime > 400) set (hotP, 0.0f);
        encoderDrag = 0;
        pressed = Hit::none;
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if ((e.position / scale()).getDistanceFrom (encoderCentre) < 36.0f && std::abs (w.deltaY) > 0.0f)
            setAlgo ((algoIndex() + (w.deltaY > 0 ? 1 : 3)) % 4);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto p = e.position / scale();
        bool hand = p.getDistanceFrom (encoderCentre) < 36.0f || p.getDistanceFrom (activeSwitch) < 30.0f || p.getDistanceFrom (hotSwitch) < 30.0f;
        for (int b = 0; b < 4; ++b) hand = hand || buttonRect (b).contains (p);
        setMouseCursor (hand ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

private:
    /** Invisible rotary: takes the mouse, the pedal draws the knob. */
    struct HiddenKnob : public juce::Slider { void paint (juce::Graphics&) override {} };
    enum class Hit { none, encoder, active, hot, button };

    static juce::Point<float> knobCentre (int i) { const float xs[3] = { 66.3f, 145.6f, 225.3f }; return { xs[i], 279.1f }; }
    static juce::Rectangle<float> buttonRect (int b)
    {
        const float xs[3] = { 266.0f, 302.5f, 339.5f }, ys[3] = { 236.0f, 273.5f, 311.0f };
        const int c = b % 2, r = b / 2;
        return { xs[c], ys[r], xs[c + 1] - xs[c], ys[r + 1] - ys[r] };
    }

    int algoIndex() const { return juce::jlimit (0, 3, juce::roundToInt (algoP->convertFrom0to1 (algoP->getValue()))); }
    float value (const char* id) const { return state.getRawParameterValue (id)->load(); }

    static void set (juce::RangedAudioParameter* p, float v01) { p->beginChangeGesture(); p->setValueNotifyingHost (v01); p->endChangeGesture(); }
    static void toggle (juce::RangedAudioParameter* p) { set (p, p->getValue() > 0.5f ? 0.0f : 1.0f); }
    void setAlgo (int a) { set (algoP, algoP->convertTo0to1 ((float) a)); repaint(); }

    void rotateCap (juce::Graphics& g, juce::Point<float> c, float r, float angle)
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
        g.reduceClipRegion (clip);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImageTransformed (art, juce::AffineTransform::scale (artW / (float) art.getWidth()).rotated (angle, c.x, c.y));
    }

    static juce::String intervalName (int st)
    {
        static const char* names[13] = { "Unison", "m2", "M2", "m3", "M3", "4th", "Tritone", "5th", "m6", "M6", "m7", "M7", "Octave" };
        if (st == 0) return "Off";
        return (st > 0 ? "+" : "-") + juce::String (std::abs (st)) + " " + names[std::abs (st)];
    }

    void drawScreen (juce::Graphics& g, int algo, bool on, bool hot)
    {
        const juce::Rectangle<float> scr (42, 124, 210, 112);
        g.setColour (juce::Colour (0xff070708)); g.fillRoundedRectangle (scr.reduced (3.0f), 5.0f);
        auto inner = scr.reduced (10.0f, 9.0f);
        const auto ink = juce::Colour (0xfff3f1ea).withAlpha (on ? 1.0f : 0.55f);

        static const char* names[4] = { "Detune", "Harmony", "Octave", "Shimmer" };
        const float pitch = value ("hz_pitch"), interval = value ("hz_interval"), mix = value ("hz_mix");
        const int st1 = Harmonizer::semitones (pitch), st2 = Harmonizer::semitones (interval);

        // small status column, like the mockup's "12"
        g.setColour (ink.withAlpha (0.7f));
        g.setFont (theme::font (8.0f, true));
        g.drawText (juce::String (algo + 1).paddedLeft ('0', 2), juce::Rectangle<float> (inner.getX(), inner.getY() + 2, 14, 10), juce::Justification::centredLeft);
        g.drawText (on ? "ON" : "BYP", juce::Rectangle<float> (inner.getX(), inner.getY() + 13, 18, 10), juce::Justification::centredLeft);
        if (hot) { g.setColour (juce::Colour (0xffff6a50)); g.drawText ("HOT", juce::Rectangle<float> (inner.getX(), inner.getY() + 24, 18, 10), juce::Justification::centredLeft); }

        auto text = inner.withTrimmedLeft (24.0f);
        g.setColour (ink);
        g.setFont (theme::font (21.0f, false));
        g.drawText (juce::String (algo + 1).paddedLeft ('0', 2) + " " + names[algo], text.removeFromTop (26.0f), juce::Justification::centredLeft);

        juce::String line;
        switch (algo)
        {
            case 0:  line = juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (2.0f + pitch * 28.0f, 0) + " cents  " + juce::String (interval * 40.0f, 0) + " ms"; break;
            case 1:  line = intervalName (st1) + (st2 != 0 ? "  &  " + intervalName (st2) : juce::String()); break;
            case 2:  line = "-1 oct " + juce::String (juce::roundToInt (pitch * 100)) + "%  +1 oct " + juce::String (juce::roundToInt (interval * 100)) + "%"; break;
            default: line = intervalName (st1) + " repeats, decay " + juce::String (juce::roundToInt (interval * 100)) + "%"; break;
        }
        // little tuning-fork glyph
        auto glyph = text.removeFromTop (20.0f);
        {
            auto gb = glyph.removeFromLeft (14.0f).reduced (2.0f, 3.0f);
            g.setColour (ink.withAlpha (0.85f));
            g.drawLine (gb.getX() + 2, gb.getY(), gb.getX() + 2, gb.getCentreY(), 1.4f);
            g.drawLine (gb.getRight() - 2, gb.getY(), gb.getRight() - 2, gb.getCentreY(), 1.4f);
            g.drawLine (gb.getX() + 2, gb.getCentreY(), gb.getRight() - 2, gb.getCentreY(), 1.4f);
            g.drawLine (gb.getCentreX(), gb.getCentreY(), gb.getCentreX(), gb.getBottom(), 1.4f);
        }
        g.setColour (ink);
        g.setFont (theme::font (12.5f, false));
        g.drawFittedText (line, glyph.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

        // bottom row: each knob's value right above that knob
        juce::String cells[3];
        switch (algo)
        {
            case 0:  cells[0] = juce::String (2.0f + pitch * 28.0f, 0) + "c"; cells[1] = juce::String (interval * 40.0f, 0) + "ms"; break;
            case 1:  cells[0] = (st1 > 0 ? "+" : "") + juce::String (st1); cells[1] = st2 == 0 ? juce::String ("Off") : (st2 > 0 ? "+" : "") + juce::String (st2); break;
            case 2:  cells[0] = juce::String (juce::roundToInt (pitch * 100)) + "%"; cells[1] = juce::String (juce::roundToInt (interval * 100)) + "%"; break;
            default: cells[0] = (st1 > 0 ? "+" : "") + juce::String (st1); cells[1] = juce::String (juce::roundToInt (interval * 100)) + "%"; break;
        }
        cells[2] = juce::String (juce::roundToInt (mix * 100)) + "%";
        static const char* labels[4][2] = { { "Detune", "Delay" }, { "Voice 1", "Voice 2" }, { "Down", "Up" }, { "Pitch", "Decay" } };
        g.setFont (theme::font (11.0f, false));
        for (int i = 0; i < 3; ++i)
        {
            const juce::String label = i < 2 ? juce::String (labels[algo][i]) : juce::String ("Mix");
            const auto cell = juce::Rectangle<float> (64, 14).withCentre ({ juce::jlimit (scr.getX() + 36.0f, scr.getRight() - 36.0f, knobCentre (i).x), scr.getBottom() - 16.0f });
            g.setColour (ink.withAlpha (0.6f));
            g.drawText (label, cell.translated (0, -12), juce::Justification::centred);
            g.setColour (ink);
            g.drawText (cells[i], cell, juce::Justification::centred);
        }
    }

    void drawButtons (juce::Graphics& g, int algo)
    {
        static const char* names[4] = { "DETUNE", "HARMONY", "OCTAVE", "SHIMMER" };
        // label above (where the artwork said SYSTEM), with the little bracket marks
        g.setColour (juce::Colour (0xff4a4744));
        g.setFont (theme::font (7.0f, true));
        g.drawText ("ALGORITHM", juce::Rectangle<float> (266, 225, 73.5f, 9), juce::Justification::centred);
        for (int b = 0; b < 4; ++b)
        {
            const auto r = buttonRect (b).reduced (1.5f);
            const bool sel = b == algo;
            juce::ColourGradient cg (juce::Colour (sel ? 0xff34312d : 0xff2a2a2b), r.getX(), r.getY(), juce::Colour (0xff141414), r.getX(), r.getBottom(), false);
            g.setGradientFill (cg); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 0.8f);
            if (sel)
            {
                g.setColour (theme::amber.withAlpha (0.25f)); g.fillRoundedRectangle (r.reduced (2.0f), 2.5f);
                g.setColour (theme::amber); g.fillRoundedRectangle (juce::Rectangle<float> (12, 2).withCentre ({ r.getCentreX(), r.getBottom() - 5 }), 1.0f);
            }
            g.setColour (sel ? theme::amber : juce::Colour (0xffdedad2));
            g.setFont (theme::font (7.0f, true));
            g.drawFittedText (names[b], r.reduced (2.0f, 4.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
        }
    }

    /** Lit: leave the photographed lit LED. Off: cover it with an unlit lens on the enclosure colour. */
    static void drawLed (juce::Graphics& g, juce::Point<float> c, bool lit, juce::Colour colour, juce::Colour body)
    {
        if (lit)
        {
            g.setColour (colour.withAlpha (0.18f)); g.fillEllipse (juce::Rectangle<float> (26, 26).withCentre (c));
            return;
        }
        juce::ColourGradient halo (body, c.x, c.y, body.withAlpha (0.0f), c.x + 13.0f, c.y, true);
        halo.addColour (0.7, body);
        g.setGradientFill (halo); g.fillEllipse (juce::Rectangle<float> (26, 26).withCentre (c));
        const auto lens = juce::Rectangle<float> (13, 13).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillEllipse (lens.expanded (1.2f).translated (0, 0.6f));
        juce::ColourGradient lg (colour.darker (1.6f).withSaturation (0.35f), lens.getCentreX(), lens.getY(), colour.darker (3.0f), lens.getCentreX(), lens.getBottom(), false);
        g.setGradientFill (lg); g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillEllipse (juce::Rectangle<float> (4, 2.5f).withCentre ({ c.x - 1.5f, c.y - 3.0f }));
    }

    void timerCallback() override
    {
        // repaint when anything shown changes from elsewhere (automation, presets, session load)
        const juce::String key = juce::String (onP->getValue()) + juce::String (algoP->getValue()) + juce::String (hotP->getValue())
                               + juce::String (value ("hz_pitch")) + juce::String (value ("hz_interval")) + juce::String (value ("hz_mix"));
        if (key != lastKey) { lastKey = key; repaint(); }
    }

    juce::AudioProcessorValueTreeState& state;
    juce::Image art;
    juce::RangedAudioParameter* onP = nullptr;
    juce::RangedAudioParameter* algoP = nullptr;
    juce::RangedAudioParameter* hotP = nullptr;
    juce::OwnedArray<HiddenKnob> knobs;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attachments;
    const juce::Point<float> encoderCentre { 304.5f, 174.2f }, activeSwitch { 68.0f, 419.3f }, hotSwitch { 291.3f, 421.0f };
    Hit pressed = Hit::none;
    float dragStartY = 0, encoderDrag = 0;
    bool encoderMoved = false, hotWasOn = false;
    juce::uint32 pressTime = 0;
    juce::String lastKey;
};
} // namespace london::ui
