#pragma once
// FriedAmp: a BE-100 style head (Amp page, 5th channel), the same size as the London head. The head is a
// photographic image built by Tools/build_friedamp.py from the mockup; the knobs, mini toggles, Bright jewel,
// Boost toggle, VU needles and channel pills are live. Positions are in FriedAmpLayout.h (native pixels).
#include "Skin.h"
#include "FriedAmpLayout.h"

namespace london::friedamp
{
using APVTS = juce::AudioProcessorValueTreeState;

/** Parameter ids of the six knobs, left to right, as printed on the panel. */
inline const char* const knobIds[6] = { "fa_gain", "fa_bass", "fa_mid", "fa_treble", "fa_presence", "fa_master" };
/** The mini toggles: FAT, C45 and the three-way SAT / off / VOICE. */
inline const char* const toggleIds[3] = { "fa_fat", "fa_c45", "fa_mode" };
/** The scales are printed from -120 to +120 degrees (0 to 10). */
constexpr float startDeg = -120.0f, endDeg = 120.0f;

//==============================================================================
/** Black bakelite chicken-head knob, drawn live over the printed scale. Sizes are in native pixels. */
class ChickenKnob : public juce::Slider
{
public:
    struct Shape { float skirt, tip, tail, tipHalf, tailHalf; };

    ChickenKnob (APVTS& state, const juce::String& paramId, juce::Point<float> centre, Shape s) : c (centre), shape (s)
    {
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters (skin::rad (360.0f + startDeg), skin::rad (360.0f + endDeg), true);
        setPopupDisplayEnabled (true, true, nullptr, 900);
        setMouseDragSensitivity (220);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, *this);
        if (auto* p = state.getParameter (paramId)) setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        const float r = juce::jmax (shape.tip, shape.tail) + 8.0f;
        where.native = juce::Rectangle<float> (2 * r, 2 * r).withCentre (c);
    }

    void place (float s) { where.place (*this, s); }

    bool hitTest (int x, int y) override
    {
        return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= getWidth() * 0.42f;
    }

    juce::String getTextFromValue (double v) override { return juce::String (v, 1); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        g.addTransform (where.xf (*this));
        const float deg = startDeg + (endDeg - startDeg) * (float) valueToProportionOfLength (getValue());
        const auto rot = AffineTransform::rotation (skin::rad (deg), c.x, c.y);
        const float R = shape.skirt;

        // the head: a round skirt with a tapered pointer, pointing up before rotation
        Path head;
        head.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        Path ptr;
        ptr.startNewSubPath (c.x - shape.tipHalf, c.y - shape.tip + 1.5f);
        ptr.quadraticTo (c.x, c.y - shape.tip - 0.5f, c.x + shape.tipHalf, c.y - shape.tip + 1.5f);
        ptr.lineTo (c.x + shape.tailHalf, c.y + shape.tail - 3.5f);
        ptr.quadraticTo (c.x, c.y + shape.tail + 1.0f, c.x - shape.tailHalf, c.y + shape.tail - 3.5f);
        ptr.closeSubPath();
        head.addPath (ptr);
        head.setUsingNonZeroWinding (true);
        head.applyTransform (rot);

        // cast shadow (light from the upper left)
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (Colours::black.withAlpha (0.07f));
            g.fillPath (head, AffineTransform::translation (2.0f + (float) i * 1.3f, 3.5f + (float) i * 1.7f));
        }
        // body: glossy black bakelite
        ColourGradient body (Colour (0xff3a3634), c.x - R * 0.65f, c.y - R, Colour (0xff0b0a0a), c.x + R * 0.55f, c.y + R * 1.1f, false);
        body.addColour (0.45, Colour (0xff1a1817));
        g.setGradientFill (body);
        g.fillPath (head);
        // the ridge along the pointer catches the light
        Path ridge;
        ridge.startNewSubPath (c.x, c.y - shape.tip + 2.5f);
        ridge.lineTo (c.x, c.y + shape.tail - 2.0f);
        ridge.applyTransform (rot);
        g.setColour (Colours::white.withAlpha (0.10f));
        g.strokePath (ridge, PathStrokeType (shape.tipHalf * 1.2f, PathStrokeType::curved, PathStrokeType::rounded));
        // the white index line inlaid near the tip
        Path line;
        line.startNewSubPath (c.x, c.y - shape.tip + 3.0f);
        line.lineTo (c.x, c.y - R * 0.6f);
        line.applyTransform (rot);
        g.setColour (Colour (0xffe9e2d0));
        g.strokePath (line, PathStrokeType (1.9f, PathStrokeType::curved, PathStrokeType::rounded));
        // top cap: a slightly raised disc with a soft highlight
        const float cap = R * 0.44f;
        g.setGradientFill (ColourGradient (Colour (0xff4a4542), c.x - cap, c.y - cap, Colour (0xff121110), c.x + cap, c.y + cap, false));
        g.fillEllipse (c.x - cap, c.y - cap, 2 * cap, 2 * cap);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawEllipse (c.x - R + 0.6f, c.y - R + 0.6f, 2 * R - 1.2f, 2 * R - 1.2f, 0.8f);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.strokePath (head, PathStrokeType (0.8f));
    }

private:
    juce::Point<float> c;
    Shape shape;
    skin::Placement where;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
/** Chrome mini toggle on a hex nut. Two positions (switches) or three (a choice: up, centre, down). */
class MiniToggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    MiniToggle (APVTS& state, const juce::String& paramId, juce::Point<float> centre, float nutRadius, float leverLength)
        : c (centre), nutR (nutRadius), lever (leverLength), param (state.getParameter (paramId)),
          attach (*param, [this] (float) { repaint(); updateTip(); })
    {
        if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (param)) positions = ch->choices.size();
        where.native = juce::Rectangle<float> (2 * nutR + 8, 2 * (lever + 5)).withCentre (c);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attach.sendInitialUpdate();
    }

    void place (float s) { where.place (*this, s); }

    /** 0 = up ... positions-1 = down. Switches are up when on. */
    int position() const
    {
        if (positions == 2) return param->getValue() > 0.5f ? 0 : 1;
        return juce::roundToInt (param->getValue() * (float) (positions - 1));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (positions == 2) { attach.setValueAsCompleteGesture (param->getValue() > 0.5f ? 0.0f : 1.0f); return; }
        // three-way: click above the nut to move up, below to move down
        const int p = position() + (e.position.y < (float) getHeight() * 0.5f ? -1 : 1);
        attach.setValueAsCompleteGesture ((float) juce::jlimit (0, positions - 1, p));
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        g.addTransform (where.xf (*this));
        const int pos = position();
        // nut: hex, chrome
        Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float a = skin::rad (30.0f + 60.0f * (float) i);
            const Point<float> pt (c.x + nutR * std::cos (a), c.y + nutR * std::sin (a));
            if (i == 0) hex.startNewSubPath (pt); else hex.lineTo (pt);
        }
        hex.closeSubPath();
        g.setColour (Colours::black.withAlpha (0.25f));
        g.fillPath (hex, AffineTransform::translation (1.2f, 1.8f));
        g.setGradientFill (ColourGradient (Colour (0xffeeeeea), c.x - nutR * 0.8f, c.y - nutR * 0.8f, Colour (0xff5d5c58), c.x + nutR * 0.8f, c.y + nutR, false));
        g.fillPath (hex);
        g.setColour (Colour (0xff3a3936));
        g.strokePath (hex, PathStrokeType (0.7f));
        const float bush = nutR * 0.55f;
        g.setGradientFill (ColourGradient (Colour (0xff2a2a28), c.x - bush, c.y - bush, Colour (0xff9a9a94), c.x + bush, c.y + bush, false));
        g.fillEllipse (c.x - bush, c.y - bush, 2 * bush, 2 * bush);

        // bat lever: foreshortened towards the viewer, tip up (0), centred, or down
        const float dir = pos == 0 ? -1.0f : (pos == positions - 1 ? 1.0f : 0.0f);
        const float len = lever * std::abs (dir);
        const Point<float> tip (c.x, c.y + dir * len);
        if (len > 0)
        {
            Path bat;
            bat.startNewSubPath (c.x - 2.2f, c.y);
            bat.lineTo (tip.x - 1.5f, tip.y);
            bat.lineTo (tip.x + 1.5f, tip.y);
            bat.lineTo (c.x + 2.2f, c.y);
            bat.closeSubPath();
            g.setColour (Colours::black.withAlpha (0.28f));
            g.fillPath (bat, AffineTransform::translation (1.8f, 2.4f));
            g.setGradientFill (ColourGradient (Colour (0xffb9b9b4), c.x - 2.2f, c.y, Colour (0xff4e4d49), c.x + 2.2f, c.y, false));
            g.fillPath (bat);
        }
        const float ballR = len > 0 ? 2.6f : 3.2f;
        g.setColour (Colours::black.withAlpha (0.3f));
        g.fillEllipse (tip.x - ballR + 1.5f, tip.y - ballR + 1.9f, 2 * ballR, 2 * ballR);
        g.setGradientFill (ColourGradient (Colours::white, tip.x - 1.4f, tip.y - 1.4f, Colour (0xff6a6964), tip.x + ballR, tip.y + ballR, true));
        g.fillEllipse (tip.x - ballR, tip.y - ballR, 2 * ballR, 2 * ballR);
    }

private:
    void updateTip() { setTooltip (param->getName (64) + ": " + param->getCurrentValueAsText()); }

    juce::Point<float> c;
    float nutR, lever;
    juce::RangedAudioParameter* param;
    juce::ParameterAttachment attach;
    int positions = 2;
    skin::Placement where;
};

//==============================================================================
/** The FriedAmp head. Bright and Boost are the same controls as on the London head (amp_bright, amp_boost). */
class Head : public skin::Surface
{
public:
    Head (APVTS& state, std::atomic<float>& inputRms, std::atomic<float>& outputRms, const juce::StringArray& channelNames)
        : skin::Surface (skin::image ("friedamp_png"), width, height),
          bright (state, "amp_bright", friedamp::bright, "friedamp_bright", true),
          boost (state, "amp_boost", friedamp::boost, "friedamp_boost"),
          vuIn (inputRms, vu[0]), vuOut (outputRms, vu[1])
    {
        // the mockup's knob: a 22 px skirt, the pointer reaching 30 px, the tail 25 px (mockup pixels)
        const ChickenKnob::Shape shape { 22.0f * knobScale, 30.5f * knobScale, 25.0f * knobScale, 3.4f * knobScale, 9.5f * knobScale };
        for (int i = 0; i < 6; ++i) addAndMakeVisible (knobs.add (new ChickenKnob (state, knobIds[i], friedamp::knobs[i], shape)));
        for (int i = 0; i < 3; ++i) addAndMakeVisible (switches.add (new MiniToggle (state, toggleIds[i], toggles[i], 8.0f, 8.0f)));
        for (auto* c : std::initializer_list<juce::Component*> { &bright, &boost, &vuIn, &vuOut }) addAndMakeVisible (c);
        for (int c = 0; c < channelNames.size(); ++c)
        {
            auto* b = pills.add (new skin::Pill (channelNames[c]));
            b->onClick = [this, c] { if (onChannel) onChannel (c); };
            addAndMakeVisible (b);
        }
    }

    std::function<void (int)> onChannel;

    void setChannel (int ch)
    {
        for (int c = 0; c < pills.size(); ++c) pills[c]->setToggleState (c == ch, juce::dontSendNotification);
    }

    void resized() override
    {
        const float s = scale();
        for (auto* k : knobs) k->place (s);
        for (auto* t : switches) t->place (s);
        bright.place (s); boost.place (s); vuIn.place (s); vuOut.place (s);
        for (int c = 0; c < pills.size(); ++c) pills[c]->setBounds (map (pillRect (c, pills.size())));
    }

    /** Channel pill c of n: the size of the London head's pills, centred on the plate where the mockup painted them. */
    static juce::Rectangle<float> pillRect (int c, int n)
    {
        const auto first = friedamp::pills[0], last = friedamp::pills[4];
        const float h = 17.5f, step = 19.2f, w = skin::amp::pills[0].getWidth();
        const juce::Point<float> centre ((first.getCentreX() + last.getCentreX()) * 0.5f, (first.getCentreY() + last.getCentreY()) * 0.5f);
        return juce::Rectangle<float> (w, h).withCentre ({ centre.x, centre.y + step * ((float) c - (float) (n - 1) * 0.5f) });
    }

private:
    juce::OwnedArray<ChickenKnob> knobs;
    juce::OwnedArray<MiniToggle> switches;
    skin::Lamp bright;
    skin::LeverSwitch boost;
    skin::VuNeedle vuIn, vuOut;
    juce::OwnedArray<skin::Pill> pills;
};
} // namespace london::friedamp
