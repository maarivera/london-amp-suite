#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// London: palette, fonts and procedural "hardware" painters (knobs, brass, tolex,
// grille, screws, jewels, footswitches, toggles, VU meters). Everything is drawn
// in code so it scales crisply with the window.
//==============================================================================
namespace london::theme
{
using juce::Colour;
inline const Colour bg        { 0xfff2ece1 };   // parchment page
inline const Colour bgDeep    { 0xffe6dccb };
inline const Colour panel     { 0xfffbf8f2 };
inline const Colour ink       { 0xff3a2f27 };
inline const Colour inkSoft   { 0xff8b7f73 };
inline const Colour line      { 0xffdcd1c0 };
inline const Colour cream     { 0xfff4ead6 };   // pedal line art / knob caps
inline const Colour parchment { 0xffefe3c8 };   // amp control panel
inline const Colour brass     { 0xffc9a35a };
inline const Colour brassDark { 0xff7d5f2c };
inline const Colour amber     { 0xfff6c768 };
inline const Colour coral     { 0xfff08a5d };
inline const Colour mint      { 0xff86c9a5 };
inline const Colour sage      { 0xff9db8a0 };

// pedal enclosures
inline const Colour compGreen { 0xff8dbfa2 };
inline const Colour driveCoral{ 0xffe2917a };
inline const Colour fuzzPurple{ 0xff8c7bb7 };
inline const Colour modBlue   { 0xffa8c8e2 };
inline const Colour dblButter { 0xffe2c77e };
inline const Colour echoRose  { 0xffd99a8e };
inline const Colour verbLilac { 0xffa99ccc };

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}
inline juce::String serifName()
{
   #if JUCE_WINDOWS
    return "Georgia";
   #else
    return juce::Font::getDefaultSerifFontName();
   #endif
}
inline juce::Font serif (float size, bool italic = false, bool bold = false)
{
    int style = juce::Font::plain;
    if (italic) style |= juce::Font::italic;
    if (bold)   style |= juce::Font::bold;
    return juce::Font (juce::FontOptions (serifName(), size, style));
}

inline void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float spread = 6.0f, float alpha = 0.10f)
{
    for (int i = 4; i >= 1; --i)
    {
        const float k = (float) i / 4.0f;
        g.setColour (juce::Colours::black.withAlpha (alpha * (1.0f - k) * 0.6f));
        g.fillRoundedRectangle (r.translated (0, spread * k * 0.6f).expanded (spread * k * 0.5f), radius + spread * k * 0.5f);
    }
}
} // namespace london::theme

//==============================================================================
namespace london::paint
{
using namespace juce;

/** Speckle / grain overlay (worn paint, tolex grain, paper). Cheap to regenerate on resize. */
inline Image grain (int w, int h, int seed, float density, float darkAlpha, float lightAlpha, float blotches = 0.0f)
{
    Image img (Image::ARGB, jmax (1, w), jmax (1, h), true);
    Graphics g (img);
    Random rng (seed);
    const int n = (int) ((float) (w * h) * density);
    for (int i = 0; i < n; ++i)
    {
        const bool dark = rng.nextBool();
        g.setColour ((dark ? Colours::black : Colours::white).withAlpha ((dark ? darkAlpha : lightAlpha) * (0.3f + 0.7f * rng.nextFloat())));
        const float s = 0.6f + rng.nextFloat() * 1.4f;
        g.fillRect ((float) rng.nextInt (jmax (1, w)), (float) rng.nextInt (jmax (1, h)), s, s);
    }
    // soft stains / wear patches
    for (int i = 0; i < (int) (blotches * 40.0f); ++i)
    {
        const float cx = rng.nextFloat() * (float) w, cy = rng.nextFloat() * (float) h;
        const float rad = 8.0f + rng.nextFloat() * 40.0f;
        ColourGradient cg (Colour (0xff6b4a2a).withAlpha (0.05f * blotches), cx, cy, Colour (0xff6b4a2a).withAlpha (0.0f), cx + rad, cy, true);
        g.setGradientFill (cg);
        g.fillEllipse (cx - rad, cy - rad * 0.7f, rad * 2, rad * 1.4f);
    }
    return img;
}

inline ColourGradient brassGradient (Rectangle<float> r, bool vertical = true)
{
    ColourGradient cg (Colour (0xffe9d08f), r.getX(), r.getY(), Colour (0xff8a6a32),
                       vertical ? r.getX() : r.getRight(), vertical ? r.getBottom() : r.getY(), false);
    cg.addColour (0.35, Colour (0xffcfaf68));
    cg.addColour (0.55, Colour (0xfff1dca2));
    cg.addColour (0.8,  Colour (0xffa9823f));
    return cg;
}

inline void screw (Graphics& g, Point<float> c, float r)
{
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillEllipse (Rectangle<float> (r * 2 + 2, r * 2 + 2).withCentre (c.translated (0.5f, 1.0f)));
    ColourGradient cg (Colour (0xffd8d4cc), c.x - r, c.y - r, Colour (0xff6e6a64), c.x + r, c.y + r, false);
    g.setGradientFill (cg);
    g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (Colour (0xff4a4640));
    const float k = r * 0.6f;
    g.drawLine (c.x - k, c.y, c.x + k, c.y, 1.2f);
    g.drawLine (c.x, c.y - k, c.x, c.y + k, 1.2f);
}

/** Faceted glass jewel lamp. */
inline void jewel (Graphics& g, Rectangle<float> r, Colour col, bool on)
{
    const auto c = r.getCentre();
    const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    r = Rectangle<float> (rad * 2, rad * 2).withCentre (c);
    if (on)
    {
        ColourGradient glow (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + rad * 2.0f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (Rectangle<float> (rad * 4, rad * 4).withCentre (c));
    }
    ColourGradient bez (Colour (0xffeeeae2), c.x - rad, c.y - rad, Colour (0xff6d6760), c.x + rad, c.y + rad, false);
    g.setGradientFill (bez); g.fillEllipse (r);
    auto glass = r.reduced (rad * 0.22f);
    const auto base = on ? col : col.darker (0.9f).withMultipliedSaturation (0.6f);
    ColourGradient gl (base.brighter (on ? 0.9f : 0.3f), glass.getCentreX() - glass.getWidth() * 0.15f, glass.getCentreY() - glass.getHeight() * 0.2f,
                       base.darker (0.5f), glass.getRight(), glass.getBottom(), true);
    g.setGradientFill (gl); g.fillEllipse (glass);
    g.setColour (Colours::white.withAlpha (on ? 0.25f : 0.12f));
    const auto gc = glass.getCentre(); const float gr = glass.getWidth() * 0.5f;
    for (int i = 0; i < 8; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 8.0f;
        g.drawLine (gc.x, gc.y, gc.x + std::cos (a) * gr * 0.9f, gc.y + std::sin (a) * gr * 0.9f, 0.6f);
    }
    g.setColour (Colours::white.withAlpha (0.75f));
    g.fillEllipse (Rectangle<float> (gr * 0.45f, gr * 0.3f).withCentre (gc.translated (-gr * 0.3f, -gr * 0.35f)));
}

/** Small round LED. */
inline void led (Graphics& g, Point<float> c, float r, Colour col, bool on)
{
    if (on)
    {
        ColourGradient glow (col.withAlpha (0.6f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 3.0f, c.y, true);
        g.setGradientFill (glow); g.fillEllipse (Rectangle<float> (r * 6, r * 6).withCentre (c));
    }
    g.setColour (on ? col.brighter (0.4f) : Colour (0xff8a7f72).withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (Colours::white.withAlpha (on ? 0.8f : 0.3f));
    g.fillEllipse (Rectangle<float> (r * 0.8f, r * 0.6f).withCentre (c.translated (-r * 0.3f, -r * 0.35f)));
}

/** Chrome stomp switch with hex nut. */
inline void footswitch (Graphics& g, Rectangle<float> r, bool down)
{
    const float d = jmin (r.getWidth(), r.getHeight());
    const auto c = r.getCentre().translated (0, down ? 1.5f : 0.0f);
    Path hex;
    for (int i = 0; i < 6; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 6.0f + MathConstants<float>::pi / 6.0f;
        const auto p = Point<float> (c.x + std::cos (a) * d * 0.5f, c.y + std::sin (a) * d * 0.5f);
        if (i == 0) hex.startNewSubPath (p); else hex.lineTo (p);
    }
    hex.closeSubPath();
    DropShadow (Colours::black.withAlpha (0.45f), 8, { 0, 3 }).drawForPath (g, hex);
    ColourGradient nut (Colour (0xfff2f0ec), c.x - d * 0.5f, c.y - d * 0.5f, Colour (0xff6f6b66), c.x + d * 0.5f, c.y + d * 0.5f, false);
    nut.addColour (0.5, Colour (0xffb9b5ae));
    g.setGradientFill (nut); g.fillPath (hex);
    g.setColour (Colour (0xff57534d)); g.strokePath (hex, PathStrokeType (1.0f));
    auto ring = Rectangle<float> (d * 0.72f, d * 0.72f).withCentre (c);
    ColourGradient rg (Colour (0xff76726c), ring.getX(), ring.getY(), Colour (0xffeeeae4), ring.getRight(), ring.getBottom(), false);
    g.setGradientFill (rg); g.fillEllipse (ring);
    auto dome = ring.reduced (d * 0.07f);
    ColourGradient dg (Colour (0xffffffff), dome.getX() + dome.getWidth() * 0.3f, dome.getY() + dome.getHeight() * 0.25f,
                       Colour (0xff8c8882), dome.getRight(), dome.getBottom(), true);
    g.setGradientFill (dg); g.fillEllipse (dome);
    g.setColour (Colours::black.withAlpha (0.25f)); g.drawEllipse (dome, 1.0f);
}

/** Chrome bat-lever toggle, lever up or down. */
inline void toggleLever (Graphics& g, Rectangle<float> r, bool up)
{
    const auto c = r.getCentre();
    const float s = jmin (r.getWidth(), r.getHeight());
    auto nut = Rectangle<float> (s * 0.55f, s * 0.55f).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.3f)); g.fillEllipse (nut.translated (0, 1.5f).expanded (1));
    ColourGradient ng (Colour (0xffeeeae4), nut.getX(), nut.getY(), Colour (0xff5d5954), nut.getRight(), nut.getBottom(), false);
    g.setGradientFill (ng); g.fillEllipse (nut);
    g.setColour (Colour (0xff2b2825)); g.fillEllipse (nut.reduced (s * 0.12f));
    const float len = s * 0.55f, w = s * 0.16f;
    Path lever;
    lever.addRoundedRectangle (-w * 0.5f, -len, w, len, w * 0.45f);
    lever.addEllipse (-w * 0.7f, -len - w * 0.4f, w * 1.4f, w * 1.4f);
    const auto tr = AffineTransform::scale (1.0f, up ? 1.0f : -1.0f).translated (c.x, c.y);
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (lever, tr.translated (1.0f, 2.0f));
    ColourGradient lg (Colour (0xffffffff), c.x - w, c.y, Colour (0xff7c7872), c.x + w, c.y, false);
    lg.addColour (0.45, Colour (0xffd5d1ca));
    g.setGradientFill (lg); g.fillPath (lever, tr);
}

//==============================================================================
enum class KnobStyle { Brass = 0, CreamFluted, CreamGold, CreamPointer, Chrome, Small };

inline void knurl (Graphics& g, Point<float> c, float rOuter, float rInner, int count, Colour col)
{
    g.setColour (col);
    for (int i = 0; i < count; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / (float) count;
        g.drawLine (c.x + std::sin (a) * rInner, c.y - std::cos (a) * rInner,
                    c.x + std::sin (a) * rOuter, c.y - std::cos (a) * rOuter, 1.0f);
    }
}

inline void pointerLine (Graphics& g, Point<float> c, float angle, float from, float to, float width, Colour col)
{
    Path p;
    p.addRoundedRectangle (-width * 0.5f, -to, width, to - from, width * 0.5f);
    g.setColour (col);
    g.fillPath (p, AffineTransform::rotation (angle).translated (c.x, c.y));
}

/** Draws a knob of the given style inside `area`. `ticks` draws an engraved scale (amp). */
inline void knob (Graphics& g, Rectangle<float> area, float angle, float start, float end,
                  KnobStyle style, Colour accent, bool ticks)
{
    const float size = jmin (area.getWidth(), area.getHeight());
    auto r = area.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();

    if (ticks)
    {
        const float tr0 = size * 0.44f, tr1 = size * 0.5f;
        for (int i = 0; i <= 10; ++i)
        {
            const float a = start + (end - start) * (float) i / 10.0f;
            g.setColour (Colour (0xff6b5440).withAlpha (0.75f));
            g.drawLine (c.x + std::sin (a) * tr0, c.y - std::cos (a) * tr0, c.x + std::sin (a) * tr1, c.y - std::cos (a) * tr1, i % 5 == 0 ? 1.6f : 1.0f);
        }
        Path arc; arc.addCentredArc (c.x, c.y, size * 0.405f, size * 0.405f, 0, start, angle, true);
        g.setColour (accent.withAlpha (0.85f));
        g.strokePath (arc, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        r = r.reduced (size * 0.13f);
    }
    else if (style == KnobStyle::Small)
    {
        Path track; track.addCentredArc (c.x, c.y, size * 0.47f, size * 0.47f, 0, start, end, true);
        g.setColour (theme::line); g.strokePath (track, PathStrokeType (2.0f));
        Path val; val.addCentredArc (c.x, c.y, size * 0.47f, size * 0.47f, 0, start, angle, true);
        g.setColour (accent); g.strokePath (val, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        r = r.reduced (size * 0.12f);
    }
    else
    {
        r = r.reduced (size * 0.04f);
    }

    const float R = r.getWidth() * 0.5f;
    g.setColour (Colours::black.withAlpha (0.28f));
    g.fillEllipse (r.translated (R * 0.06f, R * 0.14f).expanded (R * 0.02f));

    switch (style)
    {
        case KnobStyle::Brass:
        {
            ColourGradient sk (Colour (0xff5a4a38), c.x, c.y - R, Colour (0xff1f1914), c.x, c.y + R, false);
            g.setGradientFill (sk); g.fillEllipse (r);
            auto body = r.reduced (R * 0.1f);
            g.setGradientFill (brassGradient (body, false)); g.fillEllipse (body);
            knurl (g, c, body.getWidth() * 0.5f, body.getWidth() * 0.5f * 0.84f, 48, Colour (0xff5d4520).withAlpha (0.45f));
            auto top = body.reduced (body.getWidth() * 0.14f);
            ColourGradient tg (Colour (0xfff6e6b6), top.getX(), top.getY(), Colour (0xffa47e3c), top.getRight(), top.getBottom(), false);
            tg.addColour (0.5, Colour (0xffdcc184));
            g.setGradientFill (tg); g.fillEllipse (top);
            g.setColour (Colours::white.withAlpha (0.08f));
            for (float rr = 2.0f; rr < top.getWidth() * 0.5f; rr += 2.0f)
                g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.5f);
            g.setColour (Colour (0xff6b5126).withAlpha (0.6f)); g.drawEllipse (top, 0.8f);
            pointerLine (g, c, angle, R * 0.1f, R * 0.78f, jmax (2.5f, R * 0.09f), Colour (0xff231a12));
            break;
        }
        case KnobStyle::CreamFluted:
        {
            Path flute;
            const int lobes = 14;
            for (int i = 0; i <= 360; i += 2)
            {
                const float a = degreesToRadians ((float) i);
                const float rr = R * (0.93f + 0.07f * std::cos (a * (float) lobes));
                const auto p = Point<float> (c.x + std::sin (a) * rr, c.y - std::cos (a) * rr);
                if (i == 0) flute.startNewSubPath (p); else flute.lineTo (p);
            }
            flute.closeSubPath();
            ColourGradient cg (Colour (0xfffffaf0), c.x - R * 0.5f, c.y - R * 0.6f, Colour (0xffd9ccb3), c.x + R, c.y + R, false);
            g.setGradientFill (cg); g.fillPath (flute);
            g.setColour (Colour (0xffb9aa8f)); g.strokePath (flute, PathStrokeType (0.8f));
            auto cap = r.reduced (R * 0.25f);
            ColourGradient cc (Colour (0xfffffcf5), cap.getX(), cap.getY(), Colour (0xffe8dcc6), cap.getRight(), cap.getBottom(), false);
            g.setGradientFill (cc); g.fillEllipse (cap);
            pointerLine (g, c, angle, R * 0.35f, R * 0.85f, jmax (2.5f, R * 0.08f), Colour (0xff1f1a16));
            break;
        }
        case KnobStyle::CreamGold:
        {
            ColourGradient cg (Colour (0xfffff9ee), c.x - R * 0.5f, c.y - R * 0.6f, Colour (0xffd3c5aa), c.x + R, c.y + R, false);
            g.setGradientFill (cg); g.fillEllipse (r);
            knurl (g, c, R, R * 0.86f, 40, Colour (0xff8f7f66).withAlpha (0.45f));
            auto cap = r.reduced (R * 0.24f);
            g.setColour (Colour (0xff8d6c33)); g.fillEllipse (cap.expanded (1.5f));
            g.setGradientFill (brassGradient (cap, false)); g.fillEllipse (cap);
            g.setColour (Colours::white.withAlpha (0.1f));
            for (float rr = 2.0f; rr < cap.getWidth() * 0.5f; rr += 2.0f)
                g.drawEllipse (Rectangle<float> (rr * 2, rr * 2).withCentre (c), 0.5f);
            pointerLine (g, c, angle, R * 0.8f, R * 1.0f, jmax (2.5f, R * 0.08f), Colour (0xff2a221b));
            break;
        }
        case KnobStyle::CreamPointer:
        {
            ColourGradient cg (Colour (0xfffffaf0), c.x - R * 0.6f, c.y - R * 0.6f, Colour (0xffcfc1a6), c.x + R, c.y + R, false);
            g.setGradientFill (cg); g.fillEllipse (r);
            g.setColour (Colour (0xffb4a68c)); g.drawEllipse (r, 0.8f);
            Path ridge;
            ridge.addRoundedRectangle (-R * 0.16f, -R * 1.0f, R * 0.32f, R * 1.15f, R * 0.12f);
            const auto tr = AffineTransform::rotation (angle).translated (c.x, c.y);
            g.setColour (Colours::black.withAlpha (0.18f)); g.fillPath (ridge, tr.translated (1.5f, 1.5f));
            g.setColour (Colour (0xfffbf5ea)); g.fillPath (ridge, tr);
            g.setColour (Colour (0xffc9bba2)); g.strokePath (ridge, PathStrokeType (0.8f), tr);
            pointerLine (g, c, angle, R * 0.45f, R * 0.95f, jmax (2.0f, R * 0.06f), Colour (0xff1f1a16));
            break;
        }
        case KnobStyle::Chrome:
        {
            ColourGradient sk (Colour (0xff4a4744), c.x, c.y - R, Colour (0xff151413), c.x, c.y + R, false);
            g.setGradientFill (sk); g.fillEllipse (r);
            auto body = r.reduced (R * 0.08f);
            ColourGradient cg (Colour (0xfffbfbfa), body.getX(), body.getY(), Colour (0xff7a7672), body.getRight(), body.getBottom(), false);
            cg.addColour (0.45, Colour (0xffc9c6c1)); cg.addColour (0.7, Colour (0xffeeece8));
            g.setGradientFill (cg); g.fillEllipse (body);
            knurl (g, c, body.getWidth() * 0.5f, body.getWidth() * 0.5f * 0.8f, 44, Colour (0xff3d3a37).withAlpha (0.35f));
            auto top = body.reduced (body.getWidth() * 0.18f);
            ColourGradient tg (Colour (0xffe9e7e3), top.getX(), top.getY(), Colour (0xff9a968f), top.getRight(), top.getBottom(), false);
            g.setGradientFill (tg); g.fillEllipse (top);
            pointerLine (g, c, angle, R * 0.15f, R * 0.75f, jmax (2.5f, R * 0.09f), Colour (0xff1c1a18));
            break;
        }
        case KnobStyle::Small:
        default:
        {
            ColourGradient cg (Colour (0xfffffcf6), c.x - R * 0.5f, c.y - R * 0.6f, Colour (0xffded3c2), c.x + R, c.y + R, false);
            g.setGradientFill (cg); g.fillEllipse (r);
            g.setColour (theme::ink.withAlpha (0.7f)); g.drawEllipse (r, 1.4f);
            pointerLine (g, c, angle, R * 0.3f, R * 0.85f, jmax (2.0f, R * 0.12f), theme::ink);
            break;
        }
    }
}

//==============================================================================
/** Brown tolex with grain. */
inline void tolexFill (Graphics& g, Rectangle<float> r, float radius, const Image& grainImg)
{
    ColourGradient tg (Colour (0xff5a3926), r.getX(), r.getY(), Colour (0xff3a2418), r.getX(), r.getBottom(), false);
    g.setGradientFill (tg); g.fillRoundedRectangle (r, radius);
    g.saveState();
    Path clip; clip.addRoundedRectangle (r, radius); g.reduceClipRegion (clip);
    g.drawImage (grainImg, r, RectanglePlacement::stretchToFit);
    g.restoreState();
}

/** Diamond-lattice grille cloth (brown with gold piping). */
inline void diamondGrille (Graphics& g, Rectangle<float> r, float radius)
{
    g.saveState();
    Path clip; clip.addRoundedRectangle (r, radius); g.reduceClipRegion (clip);
    ColourGradient base (Colour (0xff6a4630), r.getX(), r.getY(), Colour (0xff4a2f1f), r.getX(), r.getBottom(), false);
    g.setGradientFill (base); g.fillRect (r);
    g.setColour (Colours::black.withAlpha (0.12f));
    for (float y = r.getY(); y < r.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
    g.setColour (Colours::white.withAlpha (0.04f));
    for (float x = r.getX(); x < r.getRight(); x += 3.0f) g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
    const float step = 34.0f, h = r.getHeight();
    for (float x = r.getX() - h; x < r.getRight() + h; x += step)
        for (float off : { -2.2f, 2.2f })
        {
            g.setColour (Colour (0xffd9bd82).withAlpha (0.75f));
            g.drawLine (x + off, r.getBottom(), x + off + h * 0.9f, r.getY(), 1.1f);
            g.drawLine (x + off, r.getY(), x + off + h * 0.9f, r.getBottom(), 1.1f);
        }
    ColourGradient vg (Colours::transparentBlack, r.getCentreX(), r.getCentreY(), Colours::black.withAlpha (0.35f), r.getX(), r.getY(), true);
    g.setGradientFill (vg); g.fillRect (r);
    g.restoreState();
}

/** Brass corner caps on a rectangle. */
inline void brassCorners (Graphics& g, Rectangle<float> r, float size)
{
    for (int i = 0; i < 4; ++i)
    {
        const bool right = i % 2 == 1, bottom = i >= 2;
        const float x = right ? r.getRight() - size : r.getX();
        const float y = bottom ? r.getBottom() - size : r.getY();
        Path p;
        const float t = size * 0.32f;
        p.startNewSubPath (0, 0); p.lineTo (size, 0); p.lineTo (size, t); p.lineTo (t, t); p.lineTo (t, size); p.lineTo (0, size); p.closeSubPath();
        auto tr = AffineTransform::scale (right ? -1.0f : 1.0f, bottom ? -1.0f : 1.0f).translated (right ? x + size : x, bottom ? y + size : y);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillPath (p, tr.translated (0, 1.5f));
        g.setGradientFill (brassGradient ({ x, y, size, size })); g.fillPath (p, tr);
        g.setColour (Colour (0xff6c5226)); g.strokePath (p, PathStrokeType (0.8f), tr);
        g.fillEllipse (Rectangle<float> (3.5f, 3.5f).withCentre (Point<float> (t * 0.5f, t * 0.5f).transformedBy (tr)));
    }
}

/** Analogue VU meter (level is linear RMS). 0 VU = -18 dBFS RMS. */
inline void vuMeter (Graphics& g, Rectangle<float> r, float level, const String& label)
{
    g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (r.translated (0, 2), 8.0f);
    g.setGradientFill (brassGradient (r)); g.fillRoundedRectangle (r, 8.0f);
    auto face = r.reduced (4.0f);
    g.setColour (Colour (0xff2a2119)); g.fillRoundedRectangle (face, 6.0f);
    face = face.reduced (2.0f);
    ColourGradient fg (Colour (0xfff6e7c2), face.getCentreX(), face.getY(), Colour (0xffdcc48f), face.getCentreX(), face.getBottom(), false);
    g.setGradientFill (fg); g.fillRoundedRectangle (face, 5.0f);

    const auto pivot = Point<float> (face.getCentreX(), face.getBottom() - face.getHeight() * 0.1f);
    const float rad = face.getHeight() * 0.68f;
    const float a0 = degreesToRadians (-48.0f), a1 = degreesToRadians (48.0f);
    auto angleFor = [&] (float vu) { return jmap (jlimit (-20.0f, 3.0f, vu), -20.0f, 3.0f, a0, a1); };
    Path scale; scale.addCentredArc (pivot.x, pivot.y, rad, rad, 0, a0, angleFor (0), true);
    g.setColour (Colour (0xff3a2d20)); g.strokePath (scale, PathStrokeType (1.0f));
    Path red; red.addCentredArc (pivot.x, pivot.y, rad, rad, 0, angleFor (0), a1, true);
    g.setColour (Colour (0xffc0392b)); g.strokePath (red, PathStrokeType (2.2f));
    for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float a = angleFor (vu);
        g.setColour (vu > 0 ? Colour (0xffc0392b) : Colour (0xff3a2d20));
        g.drawLine (pivot.x + std::sin (a) * rad, pivot.y - std::cos (a) * rad,
                    pivot.x + std::sin (a) * (rad + 4.0f), pivot.y - std::cos (a) * (rad + 4.0f), 1.0f);
    }
    g.setColour (Colour (0xff3a2d20));
    g.setFont (theme::serif (9.0f, true));
    g.drawText (label, face.withTrimmedTop (face.getHeight() * 0.5f).withHeight (12), Justification::centred);

    const float db = Decibels::gainToDecibels (level, -60.0f) + 18.0f;
    const float a = angleFor (db);
    g.setColour (Colours::black.withAlpha (0.2f));
    g.drawLine (pivot.x + 1, pivot.y + 1, pivot.x + 1 + std::sin (a) * rad * 1.02f, pivot.y + 1 - std::cos (a) * rad * 1.02f, 1.2f);
    g.setColour (Colour (0xff1a1410));
    g.drawLine (pivot.x, pivot.y, pivot.x + std::sin (a) * rad * 1.02f, pivot.y - std::cos (a) * rad * 1.02f, 1.2f);
    g.fillEllipse (Rectangle<float> (7, 7).withCentre (pivot));
    g.setColour (Colours::white.withAlpha (0.12f));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.4f), 5.0f);
}

/** Brass name badge with heraldic shields. */
inline void badge (Graphics& g, Rectangle<float> r, const String& title, const String& subtitle)
{
    Path plate;
    const float k = r.getHeight() * 0.32f;
    plate.startNewSubPath (r.getX() + k, r.getY());
    plate.lineTo (r.getRight() - k, r.getY());
    plate.lineTo (r.getRight(), r.getCentreY());
    plate.lineTo (r.getRight() - k, r.getBottom());
    plate.lineTo (r.getX() + k, r.getBottom());
    plate.lineTo (r.getX(), r.getCentreY());
    plate.closeSubPath();
    DropShadow (Colours::black.withAlpha (0.55f), 10, { 0, 3 }).drawForPath (g, plate);
    g.setGradientFill (brassGradient (r)); g.fillPath (plate);
    g.setColour (Colour (0xff5f4520)); g.strokePath (plate, PathStrokeType (1.5f));
    Path inner = plate;
    inner.applyTransform (AffineTransform::scale (0.95f, 0.82f, r.getCentreX(), r.getCentreY()));
    g.setColour (Colour (0xff5f4520).withAlpha (0.8f)); g.strokePath (inner, PathStrokeType (0.8f));

    auto crest = [&] (Point<float> c, float s)
    {
        Path shield;
        shield.startNewSubPath (c.x - s, c.y - s);
        shield.lineTo (c.x + s, c.y - s);
        shield.lineTo (c.x + s, c.y + s * 0.2f);
        shield.quadraticTo (c.x + s, c.y + s, c.x, c.y + s * 1.35f);
        shield.quadraticTo (c.x - s, c.y + s, c.x - s, c.y + s * 0.2f);
        shield.closeSubPath();
        g.setColour (Colour (0xff4e3818)); g.strokePath (shield, PathStrokeType (1.2f));
        g.drawLine (c.x, c.y - s * 0.8f, c.x, c.y + s * 1.1f, 1.0f);
        g.drawLine (c.x - s * 0.8f, c.y - s * 0.1f, c.x + s * 0.8f, c.y - s * 0.1f, 1.0f);
        Path crown;
        crown.startNewSubPath (c.x - s * 0.8f, c.y - s * 1.25f);
        crown.lineTo (c.x - s * 0.8f, c.y - s * 1.9f); crown.lineTo (c.x - s * 0.4f, c.y - s * 1.5f);
        crown.lineTo (c.x, c.y - s * 2.0f); crown.lineTo (c.x + s * 0.4f, c.y - s * 1.5f);
        crown.lineTo (c.x + s * 0.8f, c.y - s * 1.9f); crown.lineTo (c.x + s * 0.8f, c.y - s * 1.25f);
        crown.closeSubPath();
        g.fillPath (crown);
    };
    const float s = r.getHeight() * 0.15f;
    crest ({ r.getX() + r.getHeight() * 0.8f, r.getCentreY() + s * 0.4f }, s);
    crest ({ r.getRight() - r.getHeight() * 0.8f, r.getCentreY() + s * 0.4f }, s);

    g.setColour (Colour (0xff3d2a12));
    g.setFont (theme::serif (r.getHeight() * 0.48f, true));
    g.drawText (title, r.withTrimmedBottom (r.getHeight() * 0.24f), Justification::centred);
    g.setFont (theme::font (r.getHeight() * 0.14f, true));
    g.setColour (Colour (0xff4e3818));
    g.drawText ("- " + subtitle + " -", r.withTrimmedTop (r.getHeight() * 0.62f).withTrimmedBottom (r.getHeight() * 0.1f), Justification::centred);
}

/** Dark glass window with vents and glowing valves. */
inline void valveWindow (Graphics& g, Rectangle<float> r, bool lit)
{
    g.setColour (Colour (0xff120d0a)); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colour (0xff3a2a1e)); g.drawRoundedRectangle (r, 6.0f, 1.5f);
    auto vents = r.reduced (8, 8).withWidth (r.getWidth() * 0.3f);
    g.setColour (Colour (0xff2e241d));
    for (float y = vents.getY(); y < vents.getBottom(); y += 4.0f) g.fillRect (vents.getX(), y, vents.getWidth(), 2.0f);
    const float vw = r.getHeight() * 0.42f;
    for (int i = 0; i < 2; ++i)
    {
        auto v = Rectangle<float> (vw, r.getHeight() - 10).withCentre ({ r.getRight() - r.getHeight() * (0.9f + 0.7f * (float) i), r.getCentreY() });
        if (lit)
        {
            ColourGradient glow (Colour (0xffff8a2a).withAlpha (0.55f), v.getCentreX(), v.getCentreY() + v.getHeight() * 0.1f,
                                 Colour (0x00ff8a2a), v.getCentreX() + vw * 1.6f, v.getCentreY(), true);
            g.setGradientFill (glow); g.fillEllipse (v.expanded (vw * 0.9f, vw * 0.3f));
        }
        g.setColour (Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (v, vw * 0.45f);
        g.setColour (Colours::white.withAlpha (0.25f)); g.drawRoundedRectangle (v, vw * 0.45f, 0.8f);
        auto plateR = v.reduced (vw * 0.22f, v.getHeight() * 0.25f);
        g.setColour (lit ? Colour (0xffffb35c) : Colour (0xff5a4a3c)); g.fillRect (plateR.withWidth (1.5f).withX (plateR.getCentreX() - 0.75f));
        g.setColour (Colour (0xff8a7a6a).withAlpha (0.6f)); g.drawRect (plateR, 0.8f);
    }
    g.setColour (Colours::white.withAlpha (0.05f)); g.fillRoundedRectangle (r.withHeight (r.getHeight() * 0.45f), 6.0f);
}
} // namespace london::paint

//==============================================================================
class LondonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    LondonLookAndFeel()
    {
        using namespace london::theme;
        setColour (juce::ComboBox::backgroundColourId, panel);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::ComboBox::arrowColourId, inkSoft);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, brass.withAlpha (0.35f));
        setColour (juce::PopupMenu::highlightedTextColourId, ink);
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::buttonOnColourId, ink);
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, panel);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::ResizableWindow::backgroundColourId, bg);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, ink);
        setColour (juce::ListBox::backgroundColourId, panel);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::ToggleButton::textColourId, ink);
        setColour (juce::ToggleButton::tickColourId, ink);
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxBackgroundColourId, panel);
        setColour (juce::Slider::textBoxOutlineColourId, line);
        setColour (juce::Slider::thumbColourId, ink);
        setColour (juce::Slider::trackColourId, sage);
        setColour (juce::Slider::backgroundColourId, line);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return london::theme::font (14.0f); }
    juce::Font getPopupMenuFont() override               { return london::theme::font (14.0f); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        const auto style = (london::paint::KnobStyle) (int) s.getProperties().getWithDefault ("knobStyle", (int) london::paint::KnobStyle::Small);
        const bool ticks = (bool) s.getProperties().getWithDefault ("knobTicks", false);
        london::paint::knob (g, juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2),
                             start + pos * (end - start), start, end, style,
                             s.findColour (juce::Slider::rotarySliderFillColourId), ticks);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        using namespace london::theme;
        if (style != juce::Slider::LinearVertical) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s); return; }
        const float cx = (float) x + (float) w * 0.5f;
        for (int i = 0; i <= 12; ++i)
        {
            const float ty = (float) y + (float) h * (float) i / 12.0f;
            const float len = (i % 6 == 0) ? 9.0f : 5.0f;
            g.setColour (inkSoft.withAlpha (i == 6 ? 0.8f : 0.45f));
            g.drawLine (cx - 9.0f - len, ty, cx - 9.0f, ty, 1.0f);
            g.drawLine (cx + 9.0f, ty, cx + 9.0f + len, ty, 1.0f);
        }
        auto track = juce::Rectangle<float> (cx - 2.5f, (float) y, 5.0f, (float) h);
        g.setColour (juce::Colour (0xffc9bda9)); g.fillRoundedRectangle (track, 2.5f);
        g.setColour (juce::Colour (0xff9d907c)); g.drawRoundedRectangle (track, 2.5f, 0.8f);
        auto thumb = juce::Rectangle<float> (cx - 16.0f, sliderPos - 8.0f, 32.0f, 16.0f);
        g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (thumb.translated (0, 2), 8.0f);
        juce::ColourGradient tg (juce::Colour (0xfffffcf6), thumb.getX(), thumb.getY(), juce::Colour (0xffe3d8c6), thumb.getX(), thumb.getBottom(), false);
        g.setGradientFill (tg); g.fillRoundedRectangle (thumb, 8.0f);
        g.setColour (ink); g.drawRoundedRectangle (thumb, 8.0f, 1.6f);
        g.drawLine (thumb.getX() + 9, sliderPos, thumb.getRight() - 9, sliderPos, 1.6f);
        juce::ignoreUnused (s);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace london::theme;
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.06f)); g.fillRoundedRectangle (r.translated (0, 1.5f), r.getHeight() * 0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4, ay - 2); arrow.lineTo (ax, ay + 2); arrow.lineTo (ax + 4, ay - 2);
        g.setColour (inkSoft); g.strokePath (arrow, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (14, 1, box.getWidth() - 36, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool amp = (bool) b.getProperties().getWithDefault ("ampChannel", false);
        const bool chip = (bool) b.getProperties().getWithDefault ("darkChip", false);
        g.setFont (amp ? london::theme::serif (14.0f, false, true) : london::theme::font (chip ? 12.0f : 13.5f, ! chip));
        auto col = amp ? london::theme::ink
                 : chip ? (b.getToggleState() ? london::theme::amber : london::theme::cream.withAlpha (0.75f))
                        : b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        g.setColour (col.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 1);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace london::theme;
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const float rad = r.getHeight() * 0.5f;
        const bool on = b.getToggleState();

        if ((bool) b.getProperties().getWithDefault ("ampChannel", false))
        {
            if (on)
            {
                juce::ColourGradient glow (amber.withAlpha (0.6f), r.getCentreX(), r.getCentreY(), amber.withAlpha (0.0f), r.getRight() + 10, r.getCentreY(), true);
                g.setGradientFill (glow); g.fillRoundedRectangle (r.expanded (5), rad + 5);
            }
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (r.translated (0, 1.5f), rad);
            juce::ColourGradient pg (on ? juce::Colour (0xfffde6a8) : juce::Colour (0xfffbf5e8), r.getX(), r.getY(),
                                     on ? juce::Colour (0xfff0bf5a) : juce::Colour (0xffded2bc), r.getX(), r.getBottom(), false);
            g.setGradientFill (pg); g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colour (0xff6c5226)); g.drawRoundedRectangle (r, rad, 1.0f);
            return;
        }
        if ((bool) b.getProperties().getWithDefault ("darkChip", false))
        {
            g.setColour (on ? juce::Colour (0xff5a4a3a) : (over ? juce::Colour (0xff4a3e33) : juce::Colour (0xff3f352c)));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r, 5.0f, 1.0f);
            return;
        }

        g.setColour (juce::Colours::black.withAlpha (on ? 0.15f : 0.06f)); g.fillRoundedRectangle (r.translated (0, 1.5f), rad);
        g.setColour (on ? ink : (down ? bgDeep : over ? panel.darker (0.03f) : panel));
        g.fillRoundedRectangle (r, rad);
        g.setColour (on ? ink : line);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }
};
