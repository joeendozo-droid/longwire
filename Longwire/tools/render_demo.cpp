// Offline renderer: plays a short demo score through the engine and writes a 24-bit WAV.
#include "../Source/LongwireEngine.h"
#include <cstdio>
#include <functional>
#include <xmmintrin.h>

using namespace longwire;

struct Event { float t; std::function<void (Engine&, Params&)> fn; };

static void writeWav (const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen (path, "wb");
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 2 * 3;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 6); u16 (6); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
        for (float x : { L[i], R[i] })
        {
            int v = (int) std::lrint (clampv (x, -1.0f, 1.0f) * 8388607.0f);
            unsigned char b[3] = { (unsigned char) (v & 255), (unsigned char) ((v >> 8) & 255), (unsigned char) ((v >> 16) & 255) };
            std::fwrite (b, 1, 3, f);
        }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    _mm_setcsr (_mm_getcsr() | 0x8040); // flush denormals
    const int sr = 48000;
    const float total = 62.0f;
    Engine e; Params p; e.prepare ((float) sr); e.setParams (p);

    std::vector<Event> ev = {
        // 1. classic low D strike, sympathetic bank blooms
        { 0.2f,  [] (Engine& e, Params&) { e.noteOn (26, 1.0f); } },
        { 3.0f,  [] (Engine& e, Params&) { e.noteOff (26); } },
        // 2. D + A + D fifth stack
        { 6.0f,  [] (Engine& e, Params&) { e.noteOn (38, 0.8f); } },
        { 6.35f, [] (Engine& e, Params&) { e.noteOn (33, 0.7f); } },
        { 6.7f,  [] (Engine& e, Params&) { e.noteOn (45, 0.6f); } },
        { 9.5f,  [] (Engine& e, Params&) { e.noteOff (38); e.noteOff (33); e.noteOff (45); } },
        // 3. hard metal hit that dives down an octave
        { 13.0f, [] (Engine& e, Params& p) { p.slide = 12; p.slideTime = 1.4f; p.hardness = 0.85f; p.body = 0.55f; e.setParams (p); e.noteOn (26, 1.0f); } },
        { 16.0f, [] (Engine& e, Params&) { e.noteOff (26); } },
        // 4. scrape / rub while held, growing with mod wheel
        { 21.0f, [] (Engine& e, Params& p) { p.slide = 0; p.hardness = 0.3f; p.body = 0.2f; p.scrape = 0.35f; e.setParams (p); e.noteOn (26, 0.7f); } },
        { 23.0f, [] (Engine& e, Params&) { e.modWheel (0.5f); } },
        { 26.5f, [] (Engine& e, Params&) { e.modWheel (0.0f); e.noteOff (26); } },
        // 5. strike then pitch-bend the whole thing down (lever dive)
        { 31.0f, [] (Engine& e, Params& p) { p.scrape = 0; e.setParams (p); e.pitchBend (0); e.noteOn (31, 1.0f); } },
        // 6. dark, driven, sub-heavy "growl" register
        { 39.0f, [] (Engine& e, Params& p) { p.drive = 0.7f; p.sub = 0.6f; p.tone = 2500; p.hardness = 0.6f; p.verbMix = 0.45f; p.verbDecay = 12; e.setParams (p); e.pitchBend (0); e.noteOn (24, 1.0f); } },
        { 40.5f, [] (Engine& e, Params&) { e.noteOn (26, 0.9f); } },
        { 42.0f, [] (Engine& e, Params&) { e.noteOn (19, 1.0f); } },
        { 46.0f, [] (Engine& e, Params&) { e.allNotesOff(); } },
    };

    std::vector<float> L ((size_t) (total * sr)), R ((size_t) (total * sr));
    size_t pos = 0, ei = 0; const int blk = 256;
    float bendT = -1;
    while (pos < L.size())
    {
        const float t = (float) pos / sr;
        while (ei < ev.size() && ev[ei].t <= t) { ev[ei].fn (e, p); ++ei; }
        // section 5: slow bend down a full octave over 4 s, back up
        if (t >= 31.5f && t < 38.5f)
        {
            float b = t < 35.5f ? -(t - 31.5f) / 4.0f : -1.0f + (t - 35.5f) / 3.0f;
            e.pitchBend (b);
            if (t > 36.0f && bendT < 0) { e.noteOff (31); bendT = t; }
        }
        const int n = (int) std::min ((size_t) blk, L.size() - pos);
        e.process (&L[pos], &R[pos], n);
        pos += (size_t) n;
    }
    float peak = 0; double rms = 0; bool bad = false;
    for (size_t i = 0; i < L.size(); ++i)
    {
        if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) bad = true;
        peak = std::max (peak, std::max (std::fabs (L[i]), std::fabs (R[i])));
        rms += L[i] * L[i];
    }
    std::printf ("peak %.3f  rms %.4f  nan %d\n", peak, std::sqrt (rms / L.size()), (int) bad);
    // per-2s peaks
    for (int s = 0; s < (int) total; s += 2)
    {
        float pk = 0; for (int i = s * sr; i < (s + 2) * sr && i < (int) L.size(); ++i) pk = std::max (pk, std::fabs (L[i]));
        std::printf ("%2ds %.3f  ", s, pk); if ((s / 2) % 6 == 5) std::printf ("\n");
    }
    std::printf ("\n");
    writeWav (argc > 1 ? argv[1] : "demo.wav", L, R, sr);
}
