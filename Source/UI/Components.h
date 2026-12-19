#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace london::ui
{
using APVTS = juce::AudioProcessorValueTreeState;
using paint::KnobStyle;

//==============================================================================
/** Rotary knob with caption; shows the value while hovered or dragged. */
class Knob : public juce::Component
{
public:
    Knob (APVTS& state, const juce::String& paramId, const juce::String& caption, juce::Colour accent,
          KnobStyle style = KnobStyle::Small, juce::Colour labelColour = theme::inkSoft, bool ticks = false)
        : text (caption), labelCol (labelColour)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider.getProperties().set ("knobStyle", (int) style);
        slider.getProperties().set ("knobTicks", ticks);
        slider.onValueChange = [this] { repaint(); };
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
        param = state.getParameter (paramId);
        if (param != nullptr) slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    }

    void resized() override
    {
        auto r = getLocalBounds();
        slider.setBounds (r.removeFromTop (r.getHeight() - 18));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().removeFromBottom (18);
        const bool active = hovering || slider.isMouseButtonDown();
        g.setFont (theme::font (11.5f, true));
        g.setColour (labelCol.withMultipliedAlpha (active ? 1.0f : 0.85f));
        const auto s = active && param != nullptr ? param->getCurrentValueAsText() + " " + param->getLabel() : text.toUpperCase();
        g.drawFittedText (s.trim(), r, juce::Justification::centred, 1);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovering = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hovering = false; repaint(); }
    void mouseUp (const juce::MouseEvent&) override    { repaint(); }

    /** Centre + radius of the knob body in parent coordinates (for pedal art halos). */
    std::pair<juce::Point<float>, float> knobCircle() const
    {
        auto b = slider.getBounds().toFloat().translated ((float) getX(), (float) getY());
        return { b.getCentre(), juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 2.0f };
    }

    juce::Slider slider;

private:
    juce::String text;
    juce::Colour labelCol;
    juce::RangedAudioParameter* param = nullptr;
    bool hovering = false;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
/** Small round LED push-button (e.g. EQ on/off). */
class LedButton : public juce::Button
{
public:
    LedButton (APVTS& state, const juce::String& paramId, juce::String caption)
        : juce::Button (paramId), text (std::move (caption))
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, paramId, *this);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        auto btn = juce::Rectangle<float> (30, 30).withCentre ({ r.getCentreX(), r.getY() + 18 });
        g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillEllipse (btn.translated (0, down ? 1.0f : 2.0f));
        juce::ColourGradient bz (juce::Colour (0xfff5f1ea), btn.getX(), btn.getY(), juce::Colour (0xffa69c8f), btn.getRight(), btn.getBottom(), false);
        g.setGradientFill (bz); g.fillEllipse (btn);
        const bool on = getToggleState();
        auto lens = btn.reduced (6);
        if (on) { g.setColour (theme::amber.withAlpha (0.5f)); g.fillEllipse (lens.expanded (5)); }
        g.setColour (on ? theme::amber : juce::Colour (0xffe9dfcf)); g.fillEllipse (lens);
        g.setColour (theme::ink.withAlpha (over ? 0.6f : 0.35f)); g.drawEllipse (lens, 1.0f);
        g.setColour (theme::inkSoft);
        g.setFont (theme::font (11.0f, true));
        g.drawText (text, r.withTrimmedTop (38), juce::Justification::centredTop);
    }
private:
    juce::String text;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==============================================================================
class Choice : public juce::ComboBox
{
public:
    Choice (APVTS& state, const juce::String& paramId)
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
            addItemList (p->choices, 1);
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
    }
private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

//==============================================================================
/** Small vertical level meter (header). */
class Meter : public juce::Component, private juce::Timer
{
public:
    explicit Meter (std::atomic<float>& src) : source (src) { startTimerHz (30); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::line); g.fillRoundedRectangle (r, 3.0f);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto fill = r.withTrimmedTop (r.getHeight() * (1.0f - frac));
        g.setColour (db > -3.0f ? theme::coral : db > -12.0f ? theme::amber.darker (0.1f) : juce::Colour (0xffa89b85));
        g.fillRoundedRectangle (fill, 3.0f);
    }
private:
    void timerCallback() override { level = juce::jmax (source.load(), level * 0.85f); repaint(); }
    std::atomic<float>& source;
    float level = 0;
};

//==============================================================================
/** Tuner readout for the dark footer: cents scale, A4 reference (click to change) and note. */
class TunerStrip : public juce::Component, private juce::Timer
{
public:
    TunerStrip (const float* ring, int ringSize, std::atomic<int>& writeIdx, std::atomic<double>& rate, std::atomic<float>& reference)
        : buf (ring), size (ringSize), w (writeIdx), fs (rate), ref (reference)
    {
        frame.resize (4096);
        startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto light = theme::cream;
        g.setFont (theme::font (11.0f, true));
        g.setColour (light.withAlpha (0.55f));
        g.drawText ("TUNER", r.removeFromLeft (60), juce::Justification::centredLeft);

        auto noteArea = r.removeFromRight (40);
        refArea = r.removeFromRight (62).toNearestInt();
        r.removeFromRight (14);

        const bool has = hz > 0;
        const bool inTune = has && std::abs (cents) < 3.0f;
        // fine cents scale
        auto scale = r.reduced (6, 0);
        const float cy = scale.getCentreY();
        for (int c = -50; c <= 50; c += 2)
        {
            const float x = scale.getX() + scale.getWidth() * (float) (c + 50) / 100.0f;
            const float h = c == 0 ? 18.0f : (c % 10 == 0 ? 11.0f : 6.0f);
            g.setColour (light.withAlpha (c == 0 ? 0.85f : (c % 10 == 0 ? 0.45f : 0.22f)));
            g.drawLine (x, cy - h * 0.5f, x, cy + h * 0.5f, c == 0 ? 2.0f : 1.0f);
        }
        if (has)
        {
            const float x = scale.getX() + scale.getWidth() * (juce::jlimit (-50.0f, 50.0f, smoothCents) + 50.0f) / 100.0f;
            const auto ncol = inTune ? theme::mint : theme::amber;
            g.setColour (ncol.withAlpha (0.3f)); g.fillRoundedRectangle (juce::Rectangle<float> (8, 24).withCentre ({ x, cy }), 3.0f);
            g.setColour (ncol); g.fillRoundedRectangle (juce::Rectangle<float> (3, 20).withCentre ({ x, cy }), 1.5f);
        }

        g.setFont (theme::font (12.5f, true));
        g.setColour (light.withAlpha (0.85f));
        g.drawText ("A" + juce::String (juce::roundToInt (ref.load())), refArea.toFloat(), juce::Justification::centred);
        g.setColour (light.withAlpha (0.3f));
        g.drawVerticalLine (refArea.getRight() + 4, cy - 8, cy + 8);
        g.setFont (theme::font (13.5f, true));
        g.setColour (has ? (inTune ? theme::mint : light) : light.withAlpha (0.35f));
        g.drawText (has ? note : "-", noteArea, juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! refArea.contains (e.getPosition())) return;
        juce::PopupMenu m;
        for (int f = 430; f <= 446; ++f) m.addItem (f, "A = " + juce::String (f) + " Hz", true, juce::roundToInt (ref.load()) == f);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int f) { if (f > 0) { ref = (float) f; repaint(); } });
    }

private:
    void timerCallback() override
    {
        const double rate = fs.load();
        const int dec = rate > 100000 ? 4 : (rate > 50000 ? 2 : 1);
        const double dfs = rate / dec;
        const int N = juce::jmin (4096, (int) (dfs * 0.09));
        const int end = w.load (std::memory_order_acquire);

        double rms = 0;
        for (int i = 0; i < N; ++i)
        {
            float s = 0;
            const int base = end - (N - i) * dec;
            for (int k = 0; k < dec; ++k) s += buf[(base + k) & (size - 1)];
            frame[(size_t) i] = s / (float) dec;
            rms += frame[(size_t) i] * frame[(size_t) i];
        }
        rms = std::sqrt (rms / juce::jmax (1, N));

        const float detected = rms > 0.002 ? yin (frame.data(), N, dfs) : 0.0f;
        if (detected > 0)
        {
            const float midi = 69.0f + 12.0f * std::log2 (detected / ref.load());
            const int nearest = (int) std::round (midi);
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            note = juce::String (names[(nearest % 12 + 12) % 12]);
            cents = (midi - (float) nearest) * 100.0f;
            smoothCents = hz > 0 ? smoothCents + 0.5f * (cents - smoothCents) : cents;
            hz = detected;
            holdFrames = 8;
        }
        else if (--holdFrames <= 0)
            hz = 0;
        repaint();
    }

    float yin (const float* x, int N, double rate)
    {
        const int tauMin = (int) (rate / 1100.0), tauMax = juce::jmin (N / 2, (int) (rate / 60.0));
        const int W = N - tauMax;
        if (W < 64 || tauMax <= tauMin + 2) return 0;
        diff.assign ((size_t) tauMax + 1, 0.0f);
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float s = 0;
            for (int i = 0; i < W; ++i) { const float d = x[i] - x[i + tau]; s += d * d; }
            diff[(size_t) tau] = s;
        }
        float running = 0;
        diff[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += diff[(size_t) tau];
            diff[(size_t) tau] = running > 0 ? diff[(size_t) tau] * (float) tau / running : 1.0f;
        }
        int best = -1;
        for (int tau = juce::jmax (2, tauMin); tau < tauMax; ++tau)
            if (diff[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) return 0;
        const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const float denom = a - 2 * b + c;
        const float shift = std::abs (denom) > 1e-9f ? 0.5f * (a - c) / denom : 0.0f;
        return (float) (rate / ((float) best + shift));
    }

    const float* buf; int size;
    std::atomic<int>& w;
    std::atomic<double>& fs;
    std::atomic<float>& ref;
    std::vector<float> frame, diff;
    float hz = 0, cents = 0, smoothCents = 0;
    int holdFrames = 0;
    juce::String note;
    juce::Rectangle<int> refArea;
};
} // namespace london::ui
