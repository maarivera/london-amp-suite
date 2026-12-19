#pragma once
// Photographic skin: the amp, pedals and cabinets are images built by Tools/build_skin.py from the
// reference artwork; the controls on them are drawn live on top (pointers, needles, levers, lamps).
#include <juce_audio_processors/juce_audio_processors.h>
#include <BinaryData.h>
#include <map>
#include "Theme.h"
#include "SkinLayout.h"

namespace london::skin
{
using APVTS = juce::AudioProcessorValueTreeState;

inline juce::Image image (const juce::String& name)
{
    int size = 0;
    if (auto* data = BinaryData::getNamedResource (name.toRawUTF8(), size))
        return juce::ImageCache::getFromMemory (data, size);
    jassertfalse;
    return {};
}

/** Resamples to an exact size: halves in box-filtered steps first, so large downscales stay smooth. */
inline juce::Image fitted (juce::Image src, int w, int h)
{
    w = juce::jmax (1, w); h = juce::jmax (1, h);
    while (src.getWidth() >= 2 * w && src.getHeight() >= 2 * h)
        src = src.rescaled (src.getWidth() / 2, src.getHeight() / 2, juce::Graphics::highResamplingQuality);
    if (src.getWidth() == w && src.getHeight() == h) return src;
    return src.rescaled (w, h, juce::Graphics::highResamplingQuality);
}

/** A skin image that is drawn from a copy resampled to the exact number of physical (screen) pixels it covers,
    so HD artwork stays sharp at any window size and Windows display scale. */
class Sharp
{
public:
    Sharp() = default;
    explicit Sharp (juce::Image img) : src (std::move (img)) {}
    void set (juce::Image img) { src = std::move (img); cache = {}; }
    bool isValid() const { return src.isValid(); }

    /** The resampled copy for a destination of this size in the current user space of g. */
    const juce::Image& forSize (juce::Graphics& g, juce::Rectangle<float> dest)
    {
        const float ps = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int w = juce::roundToInt (dest.getWidth() * ps), h = juce::roundToInt (dest.getHeight() * ps);
        if (! cache.isValid() || cache.getWidth() != w || cache.getHeight() != h)
            cache = fitted (src, w, h);
        return cache;
    }
    void draw (juce::Graphics& g, juce::Rectangle<float> dest)
    {
        if (! src.isValid()) return;
        g.setOpacity (1.0f); // drawImage uses the current colour's alpha as opacity
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (forSize (g, dest), dest);
    }

private:
    juce::Image src, cache;
};

inline float rad (float deg) { return juce::degreesToRadians (deg); }
constexpr float knobStartDeg = -135.0f, knobEndDeg = 135.0f;

/** Where an element sits in its surface's native pixels, and how to draw in those pixels. */
struct Placement
{
    juce::Rectangle<float> native;
    float scale = 1.0f;

    void place (juce::Component& c, float s)
    {
        scale = s;
        c.setBounds ((native * s).getSmallestIntegerContainer());
    }
    /** Transform from native surface pixels to the component's local coordinates. */
    juce::AffineTransform xf (const juce::Component& c) const
    {
        return juce::AffineTransform::scale (scale).translated (-(float) c.getX(), -(float) c.getY());
    }
};

//==============================================================================
/** A photographic surface drawn at its native aspect ratio; children are placed in native pixels. */
class Surface : public juce::Component
{
public:
    Surface (juce::Image img, float w, float h) : bg (std::move (img)), nativeW (w), nativeH (h) {}

    float scale() const { return (float) getWidth() / nativeW; }
    float aspect() const { return nativeW / nativeH; }
    juce::Rectangle<int> map (juce::Rectangle<float> r) const { return (r * scale()).getSmallestIntegerContainer(); }
    juce::Point<float> map (juce::Point<float> p) const { return p * scale(); }

    void setImage (juce::Image img) { bg.set (std::move (img)); repaint(); }

    void paint (juce::Graphics& g) override { bg.draw (g, getLocalBounds().toFloat()); }

protected:
    Sharp bg;
    float nativeW, nativeH;
};

//==============================================================================
/** Knob painted on the artwork: draws only its pointer (or rotates a sprite, for chicken-heads). */
class Knob : public juce::Slider
{
public:
    Knob (APVTS& state, const juce::String& paramId, const PointerKnob& k)
        : spec (k)
    {
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters (rad (225.0f), rad (495.0f), true);
        setPopupDisplayEnabled (true, true, nullptr, 900);
        setMouseDragSensitivity (220);
        if (k.sprite) sprite.set (image (k.spriteName));
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, *this);
        if (auto* p = state.getParameter (paramId)) setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        where.native = juce::Rectangle<float> (2 * k.r + 8, 2 * k.r + 8).withCentre (k.c);
    }

    void place (float s) { where.place (*this, s); }

    bool hitTest (int x, int y) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom ({ (float) x, (float) y }) <= getWidth() * 0.5f;
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (where.xf (*this));
        const float deg = knobStartDeg + (knobEndDeg - knobStartDeg) * (float) valueToProportionOfLength (getValue());
        const auto c = spec.c;
        if (spec.sprite)
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            const auto r = spec.spriteRect;
            const auto& img = sprite.forSize (g, r);
            const auto t = juce::AffineTransform::scale (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight())
                               .translated (r.getX(), r.getY())
                               .rotated (rad (deg - spec.origDeg), c.x, c.y);
            g.drawImageTransformed (img, t);
            return;
        }
        const float a = rad (deg);
        const juce::Point<float> dir (std::sin (a), -std::cos (a));
        const auto p1 = c + dir * spec.r1, p2 = c + dir * spec.r2;
        // soft shadow, pointer, and a faint highlight edge so it reads as engraved/painted
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.drawLine ({ p1.translated (0.5f, 0.8f), p2.translated (0.5f, 0.8f) }, spec.width + 0.8f);
        g.setColour (spec.pointer);
        juce::Path line;
        line.startNewSubPath (p1); line.lineTo (p2);
        g.strokePath (line, juce::PathStrokeType (spec.width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawLine ({ p1.translated (-0.6f, -0.4f), p2.translated (-0.6f, -0.4f) }, 0.6f);
    }

private:
    PointerKnob spec;
    Sharp sprite;
    Placement where;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
/** Bat toggle: the artwork shows one position (spec.bakedUp); a patch with the switch flipped shows the other. */
class LeverSwitch : public juce::Component
{
public:
    LeverSwitch (APVTS& state, const juce::String& paramId, const Lever& l, const juce::String& prefix)
        : spec (l), param (state.getParameter (paramId)), attach (*param, [this] (float) { repaint(); })
    {
        flipped.set (image (prefix + "_flip_png"));
        isBool = dynamic_cast<juce::AudioParameterBool*> (param) != nullptr;
        where.native = l.patch;
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attach.sendInitialUpdate();
    }

    void place (float s) { where.place (*this, s); }

    /** Up = on for switches, the first choice for two-way selectors. */
    bool isUp() const { const float v = param->getValue(); return isBool ? v > 0.5f : v < 0.5f; }

    void paint (juce::Graphics& g) override
    {
        if (isUp() == spec.bakedUp) return; // as painted
        g.addTransform (where.xf (*this));
        flipped.draw (g, spec.patch);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        attach.setValueAsCompleteGesture (param->convertFrom0to1 (param->getValue() > 0.5f ? 0.0f : 1.0f));
    }

private:
    Lever spec;
    juce::RangedAudioParameter* param;
    juce::ParameterAttachment attach;
    Sharp flipped;
    bool isBool = false;
    Placement where;
};

//==============================================================================
/** Lamp on the artwork, painted lit or unlit (spec.lit); the "_alt" image shows the other state. */
class Lamp : public juce::Component
{
public:
    Lamp (APVTS& state, const juce::String& paramId, const LampSpot& l, const juce::String& prefix, bool clickable)
        : spec (l), param (state.getParameter (paramId)), attach (*param, [this] (float) { repaint(); }), canClick (clickable)
    {
        alt.set (image (prefix + "_alt_png"));
        where.native = l.rect;
        setInterceptsMouseClicks (clickable, false);
        if (clickable) setMouseCursor (juce::MouseCursor::PointingHandCursor);
        attach.sendInitialUpdate();
    }
    void place (float s) { where.place (*this, s); }
    void paint (juce::Graphics& g) override
    {
        if ((param->getValue() > 0.5f) == spec.lit) return; // as painted
        g.addTransform (where.xf (*this));
        alt.draw (g, where.native);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (canClick) attach.setValueAsCompleteGesture (param->getValue() > 0.5f ? 0.0f : 1.0f);
    }
private:
    LampSpot spec;
    juce::RangedAudioParameter* param;
    juce::ParameterAttachment attach;
    Sharp alt;
    bool canClick;
    Placement where;
};

//==============================================================================
/** Invisible stomp area over the painted footswitch. */
class Stomp : public juce::Button
{
public:
    Stomp (APVTS& state, const juce::String& paramId, juce::Rectangle<float> nativeRect) : juce::Button (paramId)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, paramId, *this);
        where.native = nativeRect;
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void place (float s) { where.place (*this, s); }
    bool hitTest (int x, int y) override { return getLocalBounds().toFloat().reduced (4).contains ((float) x, (float) y); }
    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        if (! down) return;
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.fillEllipse (getLocalBounds().toFloat().reduced (getWidth() * 0.18f));
    }
private:
    Placement where;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==============================================================================
/** Analogue VU needle over a painted meter face (its lettering is drawn here too). */
class VuNeedle : public juce::Component, private juce::Timer
{
public:
    VuNeedle (std::atomic<float>& rms, const amp::Vu& v) : source (rms), spec (v)
    {
        where.native = juce::Rectangle<float> (v.pivot.x - v.length - 6, v.pivot.y - v.length - 6, 2 * v.length + 12, v.length + 12);
        setInterceptsMouseClicks (false, false);
        startTimerHz (30);
    }
    void place (float s) { where.place (*this, s); }
    void paint (juce::Graphics& g) override
    {
        g.addTransform (where.xf (*this));
        const auto pv = spec.pivot;

        const float db = juce::Decibels::gainToDecibels (level, -80.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 25.0f); // 0 VU at about -18 dBFS
        const float a = rad (-46.0f + 92.0f * frac);
        const juce::Point<float> dir (std::sin (a), -std::cos (a));
        g.setColour (juce::Colours::black.withAlpha (0.15f));
        g.drawLine ({ pv.translated (0.8f, 1.0f), pv.translated (0.8f, 1.0f) + dir * spec.length }, 1.4f);
        g.setColour (spec.colour);
        g.drawLine ({ pv + dir * 3.0f, pv + dir * spec.length }, 1.4f);
    }
private:
    void timerCallback() override
    {
        level += (source.load() - level) * 0.22f;
        repaint();
    }
    std::atomic<float>& source;
    amp::Vu spec;
    float level = 0;
    Placement where;
};

//==============================================================================
/** Channel pill on the brass plate. */
class Pill : public juce::Button
{
public:
    explicit Pill (const juce::String& name) : juce::Button (name)
    {
        on.set (image ("pill_on_png")); off.set (image ("pill_off_png"));
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat();
        (getToggleState() ? on : off).draw (g, r);
        if (over && ! getToggleState()) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r.reduced (1), r.getHeight() * 0.5f); }
        g.setColour (amp::pillText);
        g.setFont (theme::font (r.getHeight() * 0.58f, true));
        g.drawText (getButtonText(), r.translated (0, 0.5f), juce::Justification::centred);
    }
private:
    Sharp on, off;
};

//==============================================================================
/** Selector over a dropdown painted on the artwork: the painted pill and chevron stay, only the live text is
    drawn, in the artwork's bilingual style ("Chorus / コーラス"). Clicking opens the usual menu. */
class ArtChoice : public juce::ComboBox
{
public:
    ArtChoice (APVTS& state, const juce::String& paramId, juce::Rectangle<float> textNative, juce::Colour textColour)
        : text (textNative), colour (textColour)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
            for (int i = 0; i < p->choices.size(); ++i) addItem (bilingual (p->choices[i]), i + 1);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    /** Native-pixel rectangle of the whole painted dropdown, and its scale. */
    void place (juce::Rectangle<float> comboNative, float s) { combo = comboNative; scale = s; setBounds ((comboNative * s).getSmallestIntegerContainer()); }

    static juce::String bilingual (const juce::String& en)
    {
        static const std::map<juce::String, juce::String> ja { { "Tremolo", juce::CharPointer_UTF8 ("\xe3\x83\x88\xe3\x83\xac\xe3\x83\xa2\xe3\x83\xad") },
                                                               { "Chorus",  juce::CharPointer_UTF8 ("\xe3\x82\xb3\xe3\x83\xbc\xe3\x83\xa9\xe3\x82\xb9") },
                                                               { "Vibrato", juce::CharPointer_UTF8 ("\xe3\x83\x93\xe3\x83\x96\xe3\x83\xa9\xe3\x83\xbc\xe3\x83\x88") },
                                                               { "Hall",    juce::CharPointer_UTF8 ("\xe3\x83\x9b\xe3\x83\xbc\xe3\x83\xab") },
                                                               { "Plate",   juce::CharPointer_UTF8 ("\xe3\x83\x97\xe3\x83\xac\xe3\x83\xbc\xe3\x83\x88") } };
        auto it = ja.find (en);
        return it == ja.end() ? en : en + " / " + it->second;
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::scale (scale).translated (-(float) getX(), -(float) getY()));
        g.setFont (japaneseFont (text.getHeight() * 0.72f));
        g.setColour (colour.withAlpha (isMouseOver() ? 1.0f : 0.92f));
        g.drawText (getText(), text.withRight (combo.getRight() - combo.getHeight()), juce::Justification::centredLeft, true);
    }
    // the ComboBox's own text label would draw over the artwork: keep it hidden
    void resized() override { juce::ComboBox::resized(); hideLabel(); }
    void lookAndFeelChanged() override { juce::ComboBox::lookAndFeelChanged(); hideLabel(); }
    void mouseEnter (const juce::MouseEvent& e) override { juce::ComboBox::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override  { juce::ComboBox::mouseExit (e); repaint(); }

private:
    /** A bold UI font that has Japanese glyphs: the first installed of the usual system ones. */
    static juce::Font japaneseFont (float height)
    {
        static const juce::String family = [] {
            const auto installed = juce::Font::findAllTypefaceNames();
            for (auto* name : { "Yu Gothic UI", "Yu Gothic", "Meiryo UI", "Meiryo", "Hiragino Sans", "Noto Sans CJK JP", "Noto Sans JP", "MS UI Gothic" })
                if (installed.contains (name)) return juce::String (name);
            return juce::String();
        }();
        if (family.isEmpty()) return theme::font (height, true);
        return juce::Font (juce::FontOptions (family, height, juce::Font::bold));
    }

    void hideLabel() { for (auto* c : getChildren()) c->setVisible (false); }

    juce::Rectangle<float> text, combo;
    juce::Colour colour;
    float scale = 1.0f;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

//==============================================================================
/** Invisible drag strip over one painted EQ fader track; its parent draws the thumb. */
class FaderStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    FaderStrip (APVTS& state, const juce::String& paramId)
        : param (state.getParameter (paramId)), attach (*param, [this] (float) { if (auto* p = getParentComponent()) p->repaint(); })
    {
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        attach.sendInitialUpdate();
    }
    float value01() const { return param->getValue(); }
    juce::String valueText() const { return param->getCurrentValueAsText() + " " + param->getLabel(); }

    std::function<float()> pixelsPerFullRange; // in component pixels

    void mouseDown (const juce::MouseEvent& e) override
    {
        attach.beginGesture(); start = param->getValue(); dragging = true;
        // clicking away from the thumb jumps it there, like a real fader grabbed at that point
        if (onJump) if (auto v = onJump (e.position.y); v >= 0.0f) { start = v; attach.setValueAsPartOfGesture (param->convertFrom0to1 (v)); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float range = pixelsPerFullRange ? pixelsPerFullRange() : 150.0f;
        const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
        const float v = juce::jlimit (0.0f, 1.0f, start - fine * (float) e.getDistanceFromDragStartY() / range);
        attach.setValueAsPartOfGesture (param->convertFrom0to1 (v));
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) attach.endGesture(); dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        attach.setValueAsCompleteGesture (param->convertFrom0to1 (param->getDefaultValue()));
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        attach.setValueAsCompleteGesture (param->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param->getValue() + w.deltaY * 0.08f)));
    }

    /** Given a y in this component, returns the value to jump to, or -1 to keep the current one. */
    std::function<float (float)> onJump;

private:
    juce::RangedAudioParameter* param;
    juce::ParameterAttachment attach;
    float start = 0.5f;
    bool dragging = false;
};
} // namespace london::skin
