// LongwireEngine.h
// Physical-model "beam" instrument: long low piano-wire strings on a metal beam,
// magnetic pickups, sympathetic resonance, beam body modes, scrape/friction,
// slide dives, drive, sub, and a long dark reverb.
// Pure C++17, no framework dependencies (used by the plugin and the offline renderer).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace longwire {

static constexpr float kPi = 3.14159265358979323846f;
inline float midiToHz (float n) { return 440.0f * std::pow (2.0f, (n - 69.0f) / 12.0f); }
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
template <typename T> inline T clampv (T x, T lo, T hi) { return std::min (hi, std::max (lo, x)); }

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) * (1.0f / 8388608.0f) - 1.0f; }
};

class DelayLine
{
public:
    void prepare (int minSize)
    {
        int n = 1; while (n < minSize) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    // d >= 1 : value written d samples ago (fractional, linear interpolation)
    float read (float d) const
    {
        d = clampv (d, 1.0f, (float) (mask - 2));
        float rp = (float) w - d;
        if (rp < 0.0f) rp += (float) (mask + 1);
        const int i0 = (int) rp;
        const float f = rp - (float) i0;
        const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * f;
    }
    int size() const { return mask + 1; }
private:
    std::vector<float> buf; int mask = 0, w = 0;
};

// Digital waveguide string with loss filter and stiffness (dispersion) allpasses.
class StringWG
{
public:
    void prepare (float sampleRate, float minFreq)
    {
        sr = sampleRate;
        dl.prepare ((int) (sr / minFreq) + 64);
        reset();
    }
    void reset() { dl.clear(); lpz = a1x = a1y = a2x = a2y = 0.0f; }

    void set (float freq, float t60, float bright, float stiff)
    {
        freq = clampv (freq, 6.0f, sr * 0.25f);
        b  = 0.03f + (1.0f - bright) * 0.80f;           // loss lowpass pole
        ap = -0.72f * stiff;                             // negative => upper partials sharpen (piano wire)
        const float apD = 2.0f * (1.0f - ap) / (1.0f + ap);
        const float lpD = b / (1.0f - b);
        period = sr / freq;
        delay = std::max (2.0f, std::min (period - apD - lpD, (float) dl.size() - 8.0f));
        g = std::pow (10.0f, -3.0f / (freq * std::max (0.05f, t60)));
    }

    float tick (float in)
    {
        const float y = dl.read (delay);
        lpz = (1.0f - b) * y + b * lpz;
        const float v = lpz * g;
        const float o1 = ap * v + a1x - ap * a1y;  a1x = v;  a1y = o1;
        const float o2 = ap * o1 + a2x - ap * a2y; a2x = o1; a2y = o2;
        dl.push (o2 + in);
        return y;
    }
    // read the travelling wave a fraction of the string length back (pickup comb)
    float tap (float frac) const { return dl.read (std::max (1.0f, frac * period)); }
    float period = 100.0f;
private:
    DelayLine dl; float sr = 48000.0f;
    float delay = 100.0f, g = 0.999f, b = 0.3f, ap = 0.0f;
    float lpz = 0, a1x = 0, a1y = 0, a2x = 0, a2y = 0;
};

struct Resonator   // two-pole modal resonator
{
    float c1 = 0, c2 = 0, gain = 0, y1 = 0, y2 = 0;
    void set (float freq, float t60, float sr)
    {
        const float r = std::pow (10.0f, -3.0f / (std::max (0.01f, t60) * sr));
        c1 = 2.0f * r * std::cos (2.0f * kPi * freq / sr);
        c2 = -r * r;
        gain = (1.0f - r);
    }
    float tick (float x) { const float y = gain * x + c1 * y1 + c2 * y2; y2 = y1; y1 = y; return y; }
    void reset() { y1 = y2 = 0; }
};

class Reverb   // 8-line feedback delay network, Householder mixing, damped
{
public:
    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& d : lines) d.prepare ((int) (0.2f * sr) + 16);
        reset();
    }
    void reset() { for (auto& d : lines) d.clear(); for (auto& z : lp) z = 0; phase = 0; }
    void set (float size, float rt60, float dampHz)
    {
        static const float base[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
        const float scale = 0.45f + size * 1.5f;
        for (int i = 0; i < 8; ++i)
        {
            len[i] = base[i] * 0.001f * scale * sr;
            g[i] = std::pow (10.0f, -3.0f * len[i] / (sr * std::max (0.2f, rt60)));
        }
        dampA = 1.0f - std::exp (-2.0f * kPi * dampHz / sr);
    }
    void process (float inL, float inR, float& outL, float& outR)
    {
        phase += 0.37f / sr; if (phase > 1.0f) phase -= 1.0f;
        const float m = std::sin (2.0f * kPi * phase) * 6.0f;
        float o[8]; float sum = 0;
        for (int i = 0; i < 8; ++i)
        {
            const float d = len[i] + ((i & 1) ? m : -m) * (i < 2 ? 1.0f : 0.0f);
            float v = lines[i].read (d);
            lp[i] += dampA * (v - lp[i]);
            o[i] = lp[i] * g[i];
            sum += o[i];
        }
        sum *= 0.25f;
        for (int i = 0; i < 8; ++i)
            lines[i].push (o[i] - sum + ((i & 1) ? inR : inL));
        outL = (o[0] + o[2] + o[4] + o[6]) * 0.5f;
        outR = (o[1] + o[3] + o[5] + o[7]) * 0.5f;
    }
private:
    std::array<DelayLine, 8> lines; float len[8] {}, g[8] {}, lp[8] {};
    float sr = 48000.0f, dampA = 0.2f, phase = 0.0f;
};

struct Params
{
    float hardness  = 0.45f;  // mallet: soft felt -> metal rod
    float strikePos = 0.13f;  // 0.02..0.5 of string length
    float decay     = 14.0f;  // string T60 while held (s)
    float damp      = 8.0f;   // T60 after key release (s)
    float bright    = 0.45f;
    float stiff     = 0.35f;  // inharmonicity
    float sympathy  = 0.5f;   // how much the D-tuned bank rings along
    int   tuning    = 0;      // 0 D Unison, 1 D Octaves, 2 Fifths, 3 Off
    float root      = 0.0f;   // transpose sympathetic bank (semitones)
    float detune    = 8.0f;   // cents spread across the bank
    float body      = 0.25f;  // beam clang
    float bodyDecay = 1.5f;
    float pickup    = 0.11f;  // pickup position
    float spread    = 0.08f;  // second pickup offset (stereo)
    float slide     = 0.0f;   // semitones at attack, glides to note
    float slideTime = 0.6f;
    float bendRange = 12.0f;
    float scrape    = 0.0f;   // friction / rubbing level while key held
    float drive     = 0.25f;
    float sub       = 0.2f;
    float tone      = 6000.0f;
    float verbSize  = 0.7f;
    float verbDecay = 6.0f;
    float verbMix   = 0.3f;
    float outputDb  = 0.0f;
};

class Engine
{
public:
    static constexpr int kVoices = 8;
    static constexpr int kSymp = 13;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) { v.str.prepare (sr, 8.0f); v.exComb.prepare ((int) (sr / 8.0f) + 64); v.active = false; }
        for (auto& s : symp) s.prepare (sr, 8.0f);
        verb.prepare (sr);
        reset();
        paramsDirty = true;
    }

    void reset()
    {
        for (auto& v : voices) { v.str.reset(); v.exComb.clear(); v.active = false; }
        for (auto& s : symp) s.reset();
        for (auto& m : modes) m.reset();
        verb.reset();
        bridgeZ = 0; for (auto& z : post) z = 0;
    }

    void setParams (const Params& np)
    {
        if (np.tuning != p.tuning || np.root != p.root || np.detune != p.detune || np.decay != p.decay
            || np.bright != p.bright || np.stiff != p.stiff || np.bodyDecay != p.bodyDecay
            || np.verbSize != p.verbSize || np.verbDecay != p.verbDecay)
            paramsDirty = true;
        p = np;
    }

    void noteOn (int note, float vel)
    {
        Voice* v = nullptr;
        for (auto& c : voices) if (! c.active) { v = &c; break; }
        if (v == nullptr)
        {   // steal the quietest released voice, else the oldest
            float best = 1e9f;
            for (auto& c : voices) if (! c.held && c.energy < best) { best = c.energy; v = &c; }
            if (v == nullptr) { uint64_t oldest = UINT64_MAX; for (auto& c : voices) if (c.age < oldest) { oldest = c.age; v = &c; } }
        }
        const bool wasActive = v->active;
        v->active = true; v->held = true; v->sustained = false;
        v->note = note; v->vel = clampv (vel, 0.0f, 1.0f); v->age = ++counter;
        v->slide = p.slide;
        v->exPos = 0;
        v->exLen = std::max (8, (int) (sr * (0.012f + (0.0006f - 0.012f) * p.hardness)));
        const float fc = 250.0f + (9000.0f - 250.0f) * p.hardness * (0.45f + 0.55f * v->vel);
        v->exA = 1.0f - std::exp (-2.0f * kPi * fc / sr);
        v->silent = 0;
        if (! wasActive) { v->energy = 0; v->subEnv = 0; v->scrapeEnv = 0; }
        updateVoicePitch (*v, true);
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.active && v.held && v.note == note)
            { v.held = false; v.sustained = sustainPedal; updateVoicePitch (v, true); }
    }
    void allNotesOff() { for (auto& v : voices) { v.held = false; v.sustained = false; } }
    void pitchBend (float norm) { bend = clampv (norm, -1.0f, 1.0f); }   // -1..1
    void modWheel (float norm) { wheel = clampv (norm, 0.0f, 1.0f); }
    void sustain (bool on)
    {
        sustainPedal = on;
        if (! on) for (auto& v : voices) if (v.sustained) { v.sustained = false; updateVoicePitch (v, true); }
    }

    void process (float* outL, float* outR, int n)
    {
        if (paramsDirty) { applySlowParams(); paramsDirty = false; }
        const float outGain = dbToGain (p.outputDb);
        const float sympIn = 0.0035f * p.sympathy;
        const float bodyGain = p.body;
        const float k = 1.0f + 10.0f * p.drive;
        const float driveNorm = 1.0f / std::sqrt (k);
        const float toneA = 1.0f - std::exp (-2.0f * kPi * p.tone / sr);
        const float pickA = 1.0f - std::exp (-2.0f * kPi * 4200.0f / sr);

        int done = 0;
        while (done < n)
        {
            const int blk = std::min (32, n - done);
            const float slideCoef = std::exp (-(float) blk / (std::max (0.005f, p.slideTime) * sr));
            for (auto& v : voices) if (v.active) { v.slide *= slideCoef; updateVoicePitch (v, false); }

            for (int i = 0; i < blk; ++i)
            {
                float L = 0, R = 0, bridge = 0, strikeSum = 0;

                for (auto& v : voices)
                {
                    if (! v.active) continue;
                    float ex = 0.0f;
                    if (v.exPos < v.exLen)
                    {
                        const float t = (float) v.exPos / (float) v.exLen;
                        const float env = std::sin (kPi * t);
                        v.exLP += v.exA * (v.rng.next() * env - v.exLP);
                        ex = v.exLP * v.vel * 2.2f;
                        ++v.exPos;
                    }
                    strikeSum += ex;

                    // friction / scrape: band-limited noise with stick-slip flutter while key held
                    const float scrTarget = v.held ? clampv (p.scrape + wheel, 0.0f, 1.0f) * (0.3f + 0.7f * v.vel) : 0.0f;
                    v.scrapeEnv += 0.0004f * (scrTarget - v.scrapeEnv);
                    if (v.scrapeEnv > 1.0e-5f)
                    {
                        v.scrPh += 9.0f / sr; if (v.scrPh > 1.0f) v.scrPh -= 1.0f;
                        const float flutter = 0.6f + 0.4f * std::sin (2.0f * kPi * v.scrPh + v.rng.next() * 0.6f);
                        v.scrLP += 0.25f * (v.rng.next() - v.scrLP);
                        ex += v.scrLP * v.scrapeEnv * flutter * 0.06f;
                    }

                    v.exComb.push (ex);
                    const float exIn = ex - 0.85f * v.exComb.read (1.0f + p.strikePos * v.str.period);
                    const float y = v.str.tick (exIn);
                    const float pl = y - v.str.tap (p.pickup);
                    const float pr = y - v.str.tap (std::min (0.5f, p.pickup + p.spread));
                    L += pl; R += pr; bridge += y;

                    const float a = std::fabs (y);
                    v.energy = std::max (a, v.energy * 0.9997f);
                    v.subEnv += 0.0015f * (a - v.subEnv);
                    v.subPh += 0.5f * v.freq / sr; if (v.subPh > 1.0f) v.subPh -= 1.0f;
                    const float s = std::sin (2.0f * kPi * v.subPh) * v.subEnv * p.sub * 2.5f;
                    L += s; R += s;

                    if (! v.held && ! v.sustained && v.exPos >= v.exLen && v.scrapeEnv < 1.0e-5f && v.energy < 2.0e-5f)
                        if (++v.silent > (int) (sr * 0.05f)) { v.active = false; v.str.reset(); v.exComb.clear(); }
                }

                // sympathetic D-tuned bank (driven by the bridge / beam)
                const float drive = bridgeZ * sympIn + strikeSum * 0.02f * p.sympathy;
                bridgeZ = bridge;
                if (p.tuning != 3 && p.sympathy > 0.0f)
                {
                    for (int s = 0; s < kSymp; ++s)
                    {
                        const float y = symp[s].tick (drive) * 6.0f * p.sympathy;
                        if (s & 1) { R += y; L += y * 0.35f; } else { L += y; R += y * 0.35f; }
                    }
                }

                // beam body clang (inharmonic free-bar modes)
                if (bodyGain > 0.0f)
                {
                    const float bin = strikeSum * bodyGain * 40.0f + bridge * 0.01f * bodyGain;
                    for (int m = 0; m < kModes; ++m)
                    {
                        const float y = modes[m].tick (bin);
                        if (m & 1) { R += y; L += y * 0.5f; } else { L += y; R += y * 0.5f; }
                    }
                }

                // pickup coil roll-off, drive, tone, DC block
                float ch[2] = { L * 0.5f, R * 0.5f };
                for (int c = 0; c < 2; ++c)
                {
                    float x = ch[c];
                    post[c * 4 + 0] += pickA * (x - post[c * 4 + 0]);           x = post[c * 4 + 0];
                    x = std::tanh (k * x) * driveNorm;
                    post[c * 4 + 1] += toneA * (x - post[c * 4 + 1]);           x = post[c * 4 + 1];
                    post[c * 4 + 2] += toneA * (x - post[c * 4 + 2]);           x = post[c * 4 + 2];
                    const float hp = x - post[c * 4 + 3]; post[c * 4 + 3] += 0.0008f * hp; x = hp;
                    ch[c] = x;
                }

                float rl, rr;
                verb.process (ch[0] * 0.4f, ch[1] * 0.4f, rl, rr);
                float ol = (ch[0] * (1.0f - 0.5f * p.verbMix) + rl * p.verbMix) * outGain;
                float orr = (ch[1] * (1.0f - 0.5f * p.verbMix) + rr * p.verbMix) * outGain;
                // gentle safety clip
                ol = ol / (1.0f + 0.15f * std::fabs (ol));
                orr = orr / (1.0f + 0.15f * std::fabs (orr));
                outL[done + i] = ol; outR[done + i] = orr;
            }
            done += blk;
        }
    }

private:
    struct Voice
    {
        StringWG str; DelayLine exComb; Rng rng;
        bool active = false, held = false, sustained = false;
        int note = 36; float vel = 0, freq = 60, slide = 0;
        int exPos = 0, exLen = 0; float exA = 0.1f, exLP = 0;
        float scrapeEnv = 0, scrLP = 0, scrPh = 0;
        float energy = 0, subEnv = 0, subPh = 0; int silent = 0;
        uint64_t age = 0;
        float lastT60 = -1;
    };

    void updateVoicePitch (Voice& v, bool force)
    {
        const float f = midiToHz ((float) v.note + v.slide + bend * p.bendRange);
        const float t60 = (v.held || v.sustained) ? p.decay : std::min (p.decay, p.damp);
        if (force || std::fabs (f - v.freq) > 1.0e-4f * f || t60 != v.lastT60)
        {
            v.freq = f; v.lastT60 = t60;
            v.str.set (f, t60, p.bright, p.stiff);
        }
    }

    void applySlowParams()
    {
        static const float tunings[3][kSymp] = {
            // D Unison: 8 x D1, 5 x D2 (like a classic beam)
            { 26, 26, 26, 26, 26, 26, 26, 26, 38, 38, 38, 38, 38 },
            // D Octaves
            { 26, 26, 26, 26, 38, 38, 38, 38, 45, 45, 50, 50, 50 },
            // Fifths (Pythagorean-ish stack on D)
            { 26, 33, 38, 45, 50, 52, 57, 26, 33, 38, 45, 50, 57 } };
        const int t = clampv (p.tuning, 0, 2);
        for (int s = 0; s < kSymp; ++s)
        {
            // deterministic spread so the bank beats/chorus like real detuned wires
            const float spreadC = (((s * 7) % kSymp) / (float) (kSymp - 1) - 0.5f) * 2.0f * p.detune;
            const float note = tunings[t][s] + p.root + spreadC / 100.0f;
            symp[s].set (midiToHz (note), p.decay * 1.2f, p.bright * 0.8f, p.stiff);
        }
        static const float ratios[kModes] = { 1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.64f };
        for (int m = 0; m < kModes; ++m)
            modes[m].set (97.0f * ratios[m], p.bodyDecay / (1.0f + 0.45f * (float) m), sr);
        verb.set (p.verbSize, p.verbDecay, 3500.0f);
        for (auto& v : voices) if (v.active) updateVoicePitch (v, true);
    }

    static constexpr int kModes = 6;
    float sr = 48000.0f;
    Params p;
    bool paramsDirty = true, sustainPedal = false;
    std::array<Voice, kVoices> voices;
    std::array<StringWG, kSymp> symp;
    std::array<Resonator, kModes> modes;
    Reverb verb;
    float bend = 0, wheel = 0, bridgeZ = 0;
    float post[8] {};
    uint64_t counter = 0;
};

} // namespace longwire
