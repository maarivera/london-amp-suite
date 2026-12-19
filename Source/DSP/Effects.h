#pragma once
#include "Biquad.h"
#include <array>
#include <cmath>

namespace london
{
//==============================================================================
/** Noise gate with hysteresis and smooth gain. */
struct NoiseGate
{
    double fs = 48000;
    OnePole envAtt, envRel, gainAtt, gainRel;
    float env = 0, gain = 1;
    bool open = true;
    float threshDb = -60;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        envAtt.setTime (fs, 0.0005); envRel.setTime (fs, 0.08);
        gainAtt.setTime (fs, 0.001);  gainRel.setTime (fs, 0.06);
        reset();
    }
    void reset() { env = 0; gain = 1; open = true; }

    inline float process (float x) noexcept
    {
        const float a = std::abs (x);
        env = a + (a > env ? envAtt.a : envRel.a) * (env - a);
        const float envDb = gainToDb (env);
        if (open && envDb < threshDb - 4.0f) open = false;
        else if (! open && envDb > threshDb) open = true;
        const float target = open ? 1.0f : 0.0f;
        gain = target + (target > gain ? gainAtt.a : gainRel.a) * (gain - target);
        return x * gain;
    }
};

//==============================================================================
/** Opto-flavoured compressor with tilt EQ and parallel mix. */
struct Compressor
{
    double fs = 48000;
    float env = 0;
    float att = 0, relFast = 0, relSlow = 0;
    float threshDb = -20, makeup = 1, mix = 1, level = 1;
    Biquad lowShelf, highShelf;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        att = (float) std::exp (-1.0 / (0.008 * fs));
        relFast = (float) std::exp (-1.0 / (0.06 * fs));
        relSlow = (float) std::exp (-1.0 / (0.5 * fs));
        reset();
    }
    void reset() { env = 0; lowShelf.reset(); highShelf.reset(); }

    void set (float sustain01, float tiltBi, float mix01, float levelDb)
    {
        threshDb = -8.0f - 34.0f * sustain01;
        makeup = dbToGain (-threshDb * 0.55f);
        mix = mix01; level = dbToGain (levelDb);
        lowShelf.lowShelf (fs, 400, -tiltBi * 6.0);
        highShelf.highShelf (fs, 1600, tiltBi * 6.0);
    }

    inline float process (float x) noexcept
    {
        const float a = x * x;
        // program dependent release: deeper compression releases slower (opto-ish)
        const float rel = env > 0.05f ? relSlow : relFast;
        env = a + (a > env ? att : rel) * (env - a);
        const float levelDb = 10.0f * std::log10 (env + 1.0e-12f);
        const float over = levelDb - threshDb;
        float grDb = 0;
        if (over > 0) grDb = -over * (1.0f - 1.0f / 4.0f);
        float wet = x * dbToGain (grDb) * makeup;
        wet = highShelf.process (lowShelf.process (wet));
        return (x + mix * (wet - x)) * level;
    }
};

//==============================================================================
/** Op-amp / diode overdrive in the classic green-pedal mould:
    720 Hz pre-emphasis, gain stage whose bandwidth narrows as drive rises,
    soft diode clipping summed with the clean signal, then tone and mid boost. */
struct Overdrive
{
    double fs = 48000;
    Biquad inHp, preLp, midBoost, toneLp, postLp, dcBlock;
    float gain = 1, level = 1;
    bool asymmetric = false;

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto* b : { &inHp, &preLp, &midBoost, &toneLp, &postLp, &dcBlock }) b->reset(); }

    void set (float drive01, float tone01, float mid01, float levelDb, bool asym = false)
    {
        asymmetric = asym;
        const double rDrive = 500.0e3 * drive01 * drive01;                 // audio-taper pot
        gain = (float) (1.0 + (51.0e3 + rDrive) / 4.7e3);                   // ~21 dB .. 41 dB
        inHp.highPass1 (fs, 720);
        preLp.lowPass1 (fs, 1.0 / (2.0 * kPi * (51.0e3 + rDrive) * 51.0e-12)); // 61 kHz .. 5.7 kHz
        midBoost.peak (fs, 760, 0.7, mid01 * 9.0);
        toneLp.lowPass (fs, 1100.0 * std::pow (6.0, tone01), 0.55);        // 1.1 kHz .. 6.6 kHz
        postLp.lowPass (fs, 7500, 0.6);
        dcBlock.highPass1 (fs, 15);
        level = dbToGain (levelDb);
    }

    /** Silicon diode pair: smooth knee, saturates at +-1. */
    static inline float diode (float h) noexcept
    {
        const float a = std::abs (h);
        return h / std::pow (1.0f + a * a * std::sqrt (a), 0.4f);
    }

    inline float process (float x) noexcept
    {
        const float h = preLp.process (inHp.process (x)) * gain;
        // asymmetrical: two diodes on one side, so that side clips later (even harmonics, more open)
        const float d = asymmetric ? (h > 0 ? diode (h) : 1.6f * diode (h / 1.6f)) : diode (h);
        float y = x + 0.55f * d;
        y = midBoost.process (y);
        y = toneLp.process (y);
        y = postLp.process (y);
        return dcBlock.process (y) * level;
    }
};

//==============================================================================
/** Two-stage silicon fuzz: soft clipped transistor stages with an interstage roll-off,
    then a gentle first-order low/high blend tone (mild mid scoop rather than a notch). */
struct Fuzz
{
    double fs = 48000;
    Biquad inHp, interLp, lp, hp, smooth, smooth2, dcBlock;
    float gain = 1, tone = 0.5f, level = 1;
    bool spitty = false;

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto* b : { &inHp, &interLp, &lp, &hp, &smooth, &smooth2, &dcBlock }) b->reset(); }

    void set (float fuzz01, float tone01, float levelDb, bool spit = false)
    {
        spitty = spit;
        gain = dbToGain (8.0f + fuzz01 * 38.0f);
        tone = tone01;
        inHp.highPass1 (fs, 90);
        interLp.lowPass1 (fs, 5500);
        lp.lowPass1 (fs, 480);
        hp.highPass1 (fs, 1100);
        smooth.lowPass (fs, 6000, 0.6);
        smooth2.lowPass (fs, 9000, 0.55);
        dcBlock.highPass1 (fs, 20);
        level = dbToGain (levelDb - 15.0f);
    }

    inline float process (float x) noexcept
    {
        float v = inHp.process (x) * gain;
        if (spitty)
        {
            // starved bias: a dead zone around zero makes notes sputter and gate as they decay
            constexpr float dead = 0.35f;
            v = v > dead ? v - dead : (v < -dead * 0.5f ? v + dead * 0.5f : 0.0f);
            v *= 1.6f;
        }
        // stage 1: asymmetric exponential knee (transistor cutoff vs saturation)
        v = v > 0 ? 1.0f - std::exp (-v) : -(1.0f - std::exp (v * 1.6f)) / 1.6f;
        // stage 2: interstage roll-off, then a second soft stage
        v = std::tanh (interLp.process (v) * 2.5f);
        v = dcBlock.process (v);
        const float y = (1.0f - tone) * lp.process (v) * 1.4f + tone * hp.process (v);
        return smooth2.process (smooth.process (y)) * level;
    }
};

//==============================================================================
/** Tremolo / chorus / vibrato (mono). */
struct Modulation
{
    enum Type { Tremolo = 0, Chorus, Vibrato };
    double fs = 48000;
    DelayLine line;
    double phase = 0, inc = 0;
    int type = 0;
    bool triangle = false;
    float depth = 0.5f, mix = 0.5f;

    void prepare (double sampleRate) { fs = sampleRate; line.prepare ((int) (0.04 * fs)); reset(); }
    void reset() { line.reset(); phase = 0; }

    void set (int t, float rateHz, float depth01, float mix01, bool tri = false)
    {
        type = t; inc = rateHz / fs; depth = depth01; mix = mix01; triangle = tri;
    }

    inline float process (float x) noexcept
    {
        phase += inc; if (phase >= 1.0) phase -= 1.0;
        const float s = triangle ? (float) (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase)
                                 : std::sin (2.0f * kPi * (float) phase);
        line.push (x);
        switch (type)
        {
            case Tremolo:
            {
                // sine: soft-square-ish "harmonic" shape; triangle: straight ramps
                const float shape = triangle ? s : std::tanh (s * 2.0f) / std::tanh (2.0f);
                const float g = 1.0f - depth * 0.5f * (1.0f + shape);
                return x + mix * (x * g - x);
            }
            case Chorus:
            {
                const float d = (float) fs * (0.007f + depth * 0.004f * (1.0f + s));
                return x * (1.0f - 0.5f * mix) + line.read (d) * mix * 0.7f;
            }
            default:
            {
                const float d = (float) fs * (0.003f + depth * 0.0025f * (1.0f + s));
                return x + mix * (line.read (d) - x);
            }
        }
    }
};

//==============================================================================
/** Tube-ish preamp + tone stack + power stage. Three voicings. Runs oversampled. */
struct AmpModel
{
    enum Channel { Glass = 0, Velvet, Lead };
    double fs = 48000;
    int ch = 0;
    Biquad inHp, miller1, stage1Lp, interHp, miller2, stage2Lp, bass, mid, treble, voice, presence, cabTame;
    float preGain = 1, master = 1, powerDrive = 1, outTrim = 1;
    float sag = 0; OnePole sagEnv;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        sagEnv.setTime (fs, 0.08);
        reset();
    }
    void reset()
    {
        for (auto* b : { &inHp, &miller1, &stage1Lp, &interHp, &miller2, &stage2Lp, &bass, &mid, &treble, &voice, &presence, &cabTame })
            b->reset();
        sagEnv.reset(); sag = 0;
    }

    /** knobs are 0..10 */
    void set (int channel, float gain, float b, float m, float t, float p, float vol)
    {
        ch = channel;
        auto knobDb = [] (float k, float range) { return (k - 5.0f) / 5.0f * range; };
        const float g01 = gain / 10.0f;

        switch (ch)
        {
            case Glass: // chimey british-flavoured clean: tight lows, bright top, edge of breakup
                inHp.highPass (fs, 110, 0.7);
                preGain = dbToGain (g01 * 30.0f - 2.0f);
                miller1.lowPass1 (fs, 14000);
                stage1Lp.lowPass (fs, 10000, 0.7);
                voice.highShelf (fs, 2800, 3.5);
                bass.lowShelf (fs, 120, knobDb (b, 10));
                mid.peak (fs, 850, 0.9, knobDb (m, 9));
                treble.highShelf (fs, 2400, knobDb (t, 10));
                powerDrive = 1.4f;
                outTrim = 1.0f;
                break;
            case Velvet: // big-headroom american clean: scooped mids, round lows
                inHp.highPass (fs, 70, 0.7);
                preGain = dbToGain (g01 * 24.0f + 6.0f);
                miller1.lowPass1 (fs, 12000);
                stage1Lp.lowPass (fs, 8500, 0.7);
                voice.peak (fs, 500, 0.7, -4.5);
                bass.lowShelf (fs, 100, knobDb (b, 11));
                mid.peak (fs, 650, 0.8, knobDb (m, 8));
                treble.highShelf (fs, 2000, knobDb (t, 10));
                powerDrive = 1.0f;
                outTrim = 1.8f;
                break;
            default: // Lead: two cascaded stages, tight and vocal
                inHp.highPass (fs, 140, 0.7);
                preGain = dbToGain (g01 * 46.0f + 2.0f);
                miller1.lowPass1 (fs, 9000);
                stage1Lp.lowPass (fs, 7000, 0.7);
                interHp.highPass1 (fs, 260);
                miller2.lowPass1 (fs, 6500);
                stage2Lp.lowPass (fs, 5500, 0.65);
                voice.peak (fs, 900, 0.8, 3.0);
                bass.lowShelf (fs, 110, knobDb (b, 9));
                mid.peak (fs, 750, 0.8, knobDb (m, 10));
                treble.highShelf (fs, 2600, knobDb (t, 9));
                powerDrive = 1.8f;
                outTrim = 0.55f;
                break;
        }
        presence.highShelf (fs, 4200, knobDb (p, 7));
        cabTame.lowPass (fs, 16000, 0.7);
        master = dbToGain ((vol / 10.0f) * 30.0f - 24.0f);
    }

    static inline float triode (float x, float bias) noexcept
    {
        // asymmetric soft clip: grid conduction squashes positive peaks harder
        const float y = x + bias;
        const float s = y > 0 ? std::tanh (y * 1.15f) : std::tanh (y * 0.85f) * 1.1f;
        return s - (bias > 0 ? std::tanh (bias * 1.15f) : std::tanh (bias * 0.85f) * 1.1f);
    }

    inline float process (float x) noexcept
    {
        float y = miller1.process (inHp.process (x) * preGain * (1.0f - 0.25f * sag));
        y = triode (y, 0.12f);
        y = stage1Lp.process (y);

        if (ch == Lead)
        {
            y = miller2.process (interHp.process (y) * 6.0f);
            y = triode (y, -0.08f);
            y = stage2Lp.process (y);
        }

        y = voice.process (y);
        y = treble.process (mid.process (bass.process (y)));
        y = presence.process (y);

        // power stage + simple supply sag
        const float pd = y * master * powerDrive;
        sag = sagEnv.process (std::min (1.0f, std::abs (pd)));
        y = std::tanh (pd) / powerDrive;
        return cabTame.process (y) * 0.9f * outTrim;
    }
};

//==============================================================================
/** 9-band graphic EQ with HPF/LPF. */
struct GraphicEQ
{
    static constexpr std::array<float, 9> freqs { 63, 125, 250, 500, 1000, 2000, 4000, 8000, 12000 };
    double fs = 48000;
    std::array<Biquad, 9> bands;
    Biquad hp, lp;

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto& b : bands) b.reset(); hp.reset(); lp.reset(); }

    void set (const std::array<float, 9>& gainsDb, float hpHz, float lpHz)
    {
        for (size_t i = 0; i < bands.size(); ++i)
            bands[i].peak (fs, freqs[i], 1.1, gainsDb[i]);
        hp.highPass (fs, hpHz, 0.707);
        lp.lowPass (fs, lpHz, 0.707);
    }

    inline float process (float x) noexcept
    {
        x = hp.process (x);
        for (auto& b : bands) x = b.process (x);
        return lp.process (x);
    }
};

//==============================================================================
/** Filter-based 1x12 cabinet with mic type, position and distance. */
struct CabSim
{
    enum Mic { Dynamic = 0, Ribbon, Condenser };
    double fs = 48000;
    Biquad hp, reso, proximity, notch, cone, breakup, micColour, lp1, lp2, lp3;

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { for (auto* b : { &hp, &reso, &proximity, &notch, &cone, &breakup, &micColour, &lp1, &lp2, &lp3 }) b->reset(); }

    /** pos: 0 = centre of cone, 1 = edge. dist: 0 = on grille, 1 = far. */
    void set (int mic, float pos, float dist, int type = 0)
    {
        double lpHz = 6200.0 * std::pow (0.62, (double) pos);     // centre bright, edge dark
        double coneDb = 3.0 - 6.0 * pos;
        double proxDb = 4.0 * (1.0 - dist);
        const double hpHz = 75.0 + 55.0 * dist;

        switch (mic)
        {
            case Ribbon:    micColour.lowShelf (fs, 250, 2.5); lpHz *= 0.78; coneDb -= 2.0; break;
            case Condenser: micColour.highShelf (fs, 6000, 2.0); lpHz *= 1.2; proxDb *= 0.5; break;
            default:        micColour.peak (fs, 4000, 1.4, 2.0); break;
        }

        // cabinet size: bigger / closed boxes resonate lower and thump harder
        double resoHz = 110, resoDb = 3.0, notchHz = 480;
        if (type == 1) { resoHz = 100; resoDb = 3.5; notchHz = 440; lpHz *= 0.96; proxDb += 0.5; }
        if (type == 2) { resoHz = 88;  resoDb = 5.0; notchHz = 400; lpHz *= 0.92; proxDb += 1.5; }

        hp.highPass (fs, type == 2 ? hpHz * 0.85 : hpHz, 0.75);
        reso.peak (fs, resoHz, 1.5, resoDb);           // cabinet / speaker resonance
        proximity.lowShelf (fs, 200, proxDb);
        notch.peak (fs, notchHz, 1.3, -2.5 - 2.0 * dist);  // boxy dip
        cone.peak (fs, 2400, 1.0, coneDb);             // presence
        breakup.peak (fs, lpHz * 0.72, 2.2, 2.5);      // cone break-up bump just before the roll-off
        lp1.lowPass (fs, lpHz, 0.8);                   // speakers fall off steeply above ~5 kHz
        lp2.lowPass (fs, lpHz * 1.05, 0.55);
        lp3.lowPass (fs, lpHz * 1.5, 0.7);
    }

    inline float process (float x) noexcept
    {
        x = hp.process (x);
        x = reso.process (x);
        x = proximity.process (x);
        x = notch.process (x);
        x = cone.process (x);
        x = breakup.process (x);
        x = micColour.process (x);
        return lp3.process (lp2.process (lp1.process (x))) * 0.85f;
    }
};

//==============================================================================
/** Stereo doubler: two short modulated delays panned apart. */
struct Doubler
{
    double fs = 48000;
    DelayLine l, r;
    Biquad toneL, toneR;
    double pl = 0, pr = 0.37;
    float width = 1, mix = 0.5f, spread = 1.0f;

    void prepare (double sampleRate) { fs = sampleRate; l.prepare ((int) (0.08 * fs)); r.prepare ((int) (0.08 * fs)); reset(); }
    void reset() { l.reset(); r.reset(); toneL.reset(); toneR.reset(); }
    /** spread: delay times 0.5x .. 2x (tight to loose); tone: dark to bright copies. */
    void set (float width01, float mix01, float spread01 = 0.5f, float tone01 = 0.7f)
    {
        width = width01; mix = mix01;
        spread = std::pow (2.0f, spread01 * 2.0f - 1.0f);
        const double f = 2500.0 * std::pow (7.0, (double) tone01);
        toneL.lowPass (fs, f, 0.6); toneR.lowPass (fs, f, 0.6);
    }

    inline void process (float& L, float& R) noexcept
    {
        const float in = 0.5f * (L + R);
        l.push (in); r.push (in);
        pl += 0.31 / fs; if (pl >= 1) pl -= 1;
        pr += 0.23 / fs; if (pr >= 1) pr -= 1;
        const float dl = toneL.process (l.read ((float) fs * spread * (0.013f + 0.0015f * std::sin (2.0f * kPi * (float) pl))));
        const float dr = toneR.process (r.read ((float) fs * spread * (0.021f + 0.0018f * std::sin (2.0f * kPi * (float) pr))));
        // width crossfades between centred and hard-panned copies
        const float wl = dl * (0.5f + 0.5f * width) + dr * (0.5f - 0.5f * width);
        const float wr = dr * (0.5f + 0.5f * width) + dl * (0.5f - 0.5f * width);
        L = L * (1.0f - 0.4f * mix) + wl * mix;
        R = R * (1.0f - 0.4f * mix) + wr * mix;
    }
};

//==============================================================================
/** Tape-style stereo echo: smoothed time (pitch glide), wow, filtered saturating feedback, ping-pong. */
struct TapeEcho
{
    double fs = 48000;
    DelayLine l, r;
    OnePole timeSmooth;
    Biquad lpL, lpR, hpL, hpR;
    double wowPhase = 0;
    float targetSamples = 1000, feedback = 0.3f, mix = 0.3f, wow = 0.2f;
    bool pingPong = false;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        l.prepare ((int) (2.2 * fs)); r.prepare ((int) (2.2 * fs));
        timeSmooth.setTime (fs, 0.25);
        timeSmooth.reset (targetSamples);
        reset();
    }
    void reset() { l.reset(); r.reset(); lpL.reset(); lpR.reset(); hpL.reset(); hpR.reset(); }

    void set (float timeMs, float fb01, float mix01, float tone01, float wow01, bool pp)
    {
        targetSamples = (float) (timeMs * 0.001 * fs);
        feedback = fb01 * 0.95f; mix = mix01; wow = wow01; pingPong = pp;
        const double lpHz = 1500.0 * std::pow (10.0, tone01 * 0.9);
        lpL.lowPass (fs, lpHz, 0.6); lpR.lowPass (fs, lpHz, 0.6);
        hpL.highPass (fs, 120, 0.6); hpR.highPass (fs, 120, 0.6);
    }

    inline void process (float& L, float& R) noexcept
    {
        const float d = timeSmooth.process (targetSamples);
        wowPhase += 0.6 / fs; if (wowPhase >= 1) wowPhase -= 1;
        const float mod = wow * (float) fs * 0.0025f * std::sin (2.0f * kPi * (float) wowPhase);
        float el = l.read (d + mod), er = r.read (d + mod * 0.9f);

        const float fl = std::tanh (hpL.process (lpL.process (el)) * feedback * 1.2f) / 1.2f;
        const float fr = std::tanh (hpR.process (lpR.process (er)) * feedback * 1.2f) / 1.2f;

        if (pingPong)
        {
            l.push (0.5f * (L + R) + fr);
            r.push (fl);
        }
        else
        {
            l.push (L + fl);
            r.push (R + fr);
        }
        L += el * mix;
        R += er * mix;
    }
};
//==============================================================================
/** Delay-line pitch shifter with correlated splices (SOLA style). One read tap moves through the delay line at
    the pitch ratio; when it runs out of room it jumps by about a window, to the spot whose waveform best matches
    where it is now (normalised cross-correlation), and crossfades there. Matching the waveform keeps the
    splices from cancelling or warbling, which a plain two-tap shifter does on single notes. */
struct PitchShifter
{
    DelayLine line;
    double fs = 48000;
    float window = 2400, minD = 144, d = 1300, dOld = 0;
    int fadeLen = 384, fadePos = 0, corrHalf = 128, search = 300;
    bool fading = false;

    void prepare (double sampleRate, double maxWindowSec)
    {
        fs = sampleRate;
        line.prepare ((int) ((maxWindowSec + 0.03) * fs) + 64);
        minD = (float) (0.003 * fs);
        fadeLen = (int) (0.008 * fs);
        corrHalf = (int) (0.0027 * fs);
        search = (int) (0.0065 * fs);   // +-6.5 ms: a full period of a low E
        setWindow (fs, 0.05);
        reset();
    }
    void reset() { line.reset(); d = minD + 0.5f * window; fading = false; fadePos = 0; }
    void setWindow (double sampleRate, double sec) { window = (float) (sec * sampleRate); }

    /** Jump (in samples, >0 = further back) from delay `from` that best matches the waveform there. */
    int bestJump (float from, int nominal, int sign) const noexcept
    {
        const int a0 = (int) from;
        double ea = 0;
        for (int k = -corrHalf; k < corrHalf; ++k) { const float v = line.at (a0 + k); ea += (double) v * v; }
        int best = nominal; double bestScore = -2.0;
        for (int j = nominal - search; j <= nominal + search; j += 2)
        {
            const int b0 = a0 + sign * j;
            double ab = 0, eb = 0;
            for (int k = -corrHalf; k < corrHalf; k += 2)
            {
                const float va = line.at (a0 + k), vb = line.at (b0 + k);
                ab += (double) va * vb; eb += (double) vb * vb;
            }
            const double score = ab / std::sqrt (ea * 0.5 * eb + 1e-12);
            if (score > bestScore) { bestScore = score; best = j; }
        }
        return best;
    }

    inline float process (float x, float ratio) noexcept
    {
        line.push (x);
        const float rate = 1.0f - ratio;            // delay change per output sample
        d += rate;
        if (fading) dOld += rate;

        const float maxD = minD + window;
        if (! fading)
        {
            const float margin = (float) fadeLen * std::abs (rate) + (float) corrHalf + 2.0f;
            const bool tooNew = rate < 0.0f && d < minD + margin;      // pitch up: catching up with the input
            const bool tooOld = rate > 0.0f && d > maxD - margin;      // pitch down: falling behind
            if (tooNew || tooOld)
            {
                const int nominal = (int) (0.6f * window);
                const int sign = tooNew ? 1 : -1;
                const int j = bestJump (d, nominal, sign);
                dOld = d;
                d = std::clamp (d + (float) (sign * j), minD, maxD + (float) fadeLen);
                fading = true; fadePos = 0;
            }
        }

        const float now = line.read (d);
        if (! fading) return now;
        const float t = (float) (++fadePos) / (float) fadeLen;
        const float g = 0.5f - 0.5f * std::cos (kPi * std::min (1.0f, t));
        const float out = line.read (dOld) * (1.0f - g) + now * g;
        if (fadePos >= fadeLen) fading = false;
        return out;
    }
};

/** Schroeder allpass (diffuser). */
struct Allpass
{
    std::vector<float> buf; int pos = 0; float g = 0.6f;
    void prepare (int len, float gain) { buf.assign ((size_t) std::max (1, len), 0.0f); pos = 0; g = gain; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    inline float process (float x) noexcept
    {
        const float d = buf[(size_t) pos];
        const float y = d - g * x;
        buf[(size_t) pos] = x + g * y;
        if (++pos >= (int) buf.size()) pos = 0;
        return y;
    }
};

//==============================================================================
/** "Evenflow" multi-algorithm pitch pedal. Produces the wet voices only (stereo); the caller blends with dry.
    Detune: two voices a few cents down / up, optional short delay (thickener).
    Harmony: two voices at fixed intervals (-12..+12 semitones each; voice 2 at 0 = off).
    Octave: one octave down and one octave up, each with its own level.
    Shimmer: diffused feedback delay with a pitch shifter in the loop (repeats climb in pitch).
    Hotswitch glides every voice up an octave. */
struct Harmonizer
{
    enum Algo { Detune = 0, Harmony, Octave, Shimmer };
    double fs = 48000;
    PitchShifter a, b, shim;
    DelayLine pre, loop;
    std::array<Allpass, 4> diff;
    Biquad subLp, upHp, loopLp, loopHp;
    OnePole hotGlide;
    int algo = Harmony;
    float semis1 = 7, semis2 = 0, cents = 10, preDelay = 0, levelDown = 1, levelUp = 0, feedback = 0.5f, hotTarget = 0;
    float shimFb = 0;
    bool voice2 = false;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        a.prepare (fs, 0.1); b.prepare (fs, 0.1); shim.prepare (fs, 0.1);
        pre.prepare ((int) (0.05 * fs));
        loop.prepare ((int) (0.4 * fs));
        const int lens[4] = { 142, 107, 379, 277 };
        for (size_t i = 0; i < diff.size(); ++i) diff[i].prepare ((int) (lens[i] * fs / 44100.0), 0.62f);
        hotGlide.setTime (fs, 0.12);
        reset();
    }
    void reset()
    {
        a.reset(); b.reset(); shim.reset(); pre.reset(); loop.reset();
        for (auto& d : diff) d.reset();
        for (auto* f : { &subLp, &upHp, &loopLp, &loopHp }) f->reset();
        hotGlide.reset (hotTarget); shimFb = 0;
    }

    /** Knob position (0..1) to a semitone step, -12..+12. */
    static int semitones (float k01) noexcept { return (int) std::lround (std::clamp (k01, 0.0f, 1.0f) * 24.0f - 12.0f); }

    /** pitch01 / interval01 mean different things per algorithm (see the struct comment). */
    void set (int algorithm, float pitch01, float interval01, bool hot)
    {
        algo = std::clamp (algorithm, 0, 3);
        hotTarget = hot ? 12.0f : 0.0f;
        switch (algo)
        {
            case Detune:
                cents = 2.0f + pitch01 * 28.0f;
                preDelay = interval01 * 0.04f * (float) fs;
                a.setWindow (fs, 0.03); b.setWindow (fs, 0.03);
                break;
            case Harmony:
                semis1 = (float) semitones (pitch01); semis2 = (float) semitones (interval01);
                voice2 = semitones (interval01) != 0;
                a.setWindow (fs, 0.05); b.setWindow (fs, 0.05);
                break;
            case Octave:
                levelDown = pitch01; levelUp = interval01;
                a.setWindow (fs, 0.06); b.setWindow (fs, 0.05);
                break;
            default:
                semis1 = (float) semitones (pitch01);
                feedback = interval01 * 0.9f;
                shim.setWindow (fs, 0.06);
                break;
        }
        subLp.lowPass (fs, 1400, 0.7);
        upHp.highPass (fs, 180, 0.7);
        loopLp.lowPass (fs, 7000, 0.6);
        loopHp.highPass (fs, 250, 0.6);
    }

    static inline float ratio (float st) noexcept { return std::exp2 (st / 12.0f); }

    inline void process (float x, float& l, float& r) noexcept
    {
        const float hot = hotGlide.process (hotTarget);
        switch (algo)
        {
            case Detune:
            {
                pre.push (x);
                const float in = preDelay > 1.0f ? pre.read (preDelay) : x;
                l = a.process (in, ratio (hot - cents * 0.01f));
                r = b.process (in, ratio (hot + cents * 0.01f));
                break;
            }
            case Harmony:
            {
                const float v1 = a.process (x, ratio (semis1 + hot));
                const float v2 = voice2 ? b.process (x, ratio (semis2 + hot)) : (b.process (x, 1.0f), 0.0f);
                if (! voice2) { l = r = v1; }
                else { l = 0.85f * v1 + 0.4f * v2; r = 0.4f * v1 + 0.85f * v2; } // voice 1 leans left, voice 2 right
                break;
            }
            case Octave:
            {
                const float dn = subLp.process (a.process (x, ratio (hot - 12.0f))) * levelDown * 1.3f;
                const float up = upHp.process (b.process (x, ratio (hot + 12.0f))) * levelUp;
                l = r = dn + up;
                break;
            }
            default:
            {
                float d = 0.5f * x + shimFb;
                for (auto& ap : diff) d = ap.process (d);
                loop.push (d);
                const float tl = loop.read (0.19f * (float) fs), tr = loop.read (0.253f * (float) fs);
                const float shifted = shim.process (0.5f * (tl + tr), ratio (semis1 + hot));
                shimFb = std::tanh (loopHp.process (loopLp.process (shifted)) * feedback * 1.1f) / 1.1f;
                l = 1.6f * tl; r = 1.6f * tr;
                break;
            }
        }
    }
};

//==============================================================================
/** Click track: accented downbeat every 4 beats. Phase can follow a host transport. */
struct Metronome
{
    double fs = 48000, samplesPerBeat = 24000, pos = 0;
    int beat = 0;
    float env = 0, decay = 0.999f, freq = 1000;
    double phase = 0;

    void prepare (double sampleRate) { fs = sampleRate; decay = (float) std::exp (-1.0 / (0.025 * fs)); reset(); }
    void reset() { pos = 0; beat = 0; env = 0; phase = 0; }
    void setBpm (float bpm) { samplesPerBeat = fs * 60.0 / std::max (20.0f, bpm); }

    inline float process() noexcept
    {
        if (pos <= 0.0)
        {
            env = 1.0f;
            freq = (beat % 4 == 0) ? 1600.0f : 1000.0f;
            beat = (beat + 1) % 4;
            pos += samplesPerBeat;
        }
        pos -= 1.0;
        phase += freq / fs; if (phase >= 1) phase -= 1;
        const float out = env * std::sin (2.0f * kPi * (float) phase);
        env *= decay;
        return out;
    }
};
} // namespace london
