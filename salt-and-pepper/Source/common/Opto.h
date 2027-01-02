#pragma once
// Light-cell levelling: quick grab, half the release fast, the rest slower the longer it has worked.
#include "Spice.h"
namespace shx
{
/** How one unit's light cell and tubes behave. */
struct Cell { float attack, limitAttack, half, hold, perDb, ratio, limitRatio, knee, limitKnee, drive, bias; };
class Cure : public SpiceProcessor
{
public:
    Cure (const char* n, std::vector<PDef> d, std::vector<Preset> p, Cell c_) : SpiceProcessor (n, std::move (d), std::move (p), capBits ({ vyno::sRatio, vyno::sLevel })), cell (c_) {}
    const Cell cell; std::atomic<float> spare[3] { { 100 }, { 0 }, { 0 } };
    std::atomic<float>* maybe (const char* id, int k) { auto it = raws.find (id); return it != raws.end() ? it->second : &spare[k]; }
    std::atomic<float>*pr = raw ("pr"), *gain = raw ("gain"), *mode = raw ("mode"), *emph = raw ("emph"), *cure = maybe ("cure", 0), *warm = maybe ("warm", 1), *hum = maybe ("hum", 2), *mix = raw ("mix"), *vu = raw ("vu"); std::atomic<float> gr { 0 }, inVu { 0 }, outVu { 0 };
    static float threshold (float x) { return -.48f * x; }
    float curve (float db, float x, bool lim) const { return x < .5f ? 0.0f : -compCurve (db, threshold (x), lim ? cell.limitRatio : cell.ratio, lim ? cell.limitKnee : cell.knee); }
    void prepare (double sr, int block) override { over.prepare (1, block); setLatencySamples (over.latency()); fast = slow = memo = lev = 0; sh.reset(); sh.set (SvfCoef::HighShelf, 2500, .7, 0, sr); lastE = 0; g0 = db2lin (*gain); m0 = *mix * .01f; w0 = *warm * .01f; ramp.assign ((size_t) jmax (32, block), 0); vi = vo = 0; }
    void render (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override { for (int at = 0; at < io.getNumSamples(); at += (int) ramp.size()) { juce::AudioBuffer<float> b (io.getArrayOfWritePointers(), io.getNumChannels(), at, jmin ((int) ramp.size(), io.getNumSamples() - at)); part (b); } }
    void part (juce::AudioBuffer<float>& io)
    {
        const int n = io.getNumSamples(), nc = io.getNumChannels(); const float x = *pr, e = *emph * .12f, cu = *cure * .01f, sm = 1 - coefMs (20, rate), tg = db2lin (*gain), tm = *mix * .01f, tw = *warm * .01f, up = coefMs (.2, rate), dn = coefMs (12, rate), at = coefMs (*mode > .5f ? cell.limitAttack : cell.attack, rate), rf = coefMs (cell.half, rate), mu = coefMs (2500, rate), vt = coefMs (110, rate); const bool lim = *mode > .5f;
        if (e != lastE) { sh.set (SvfCoef::HighShelf, 2500, .7, e, rate); lastE = e; } const float rs = coefMs (jlimit (200.0f, 12000.0f, (cell.hold + cell.perDb * jmin (10.0f, memo)) * cu), rate); float worst = 0;
        for (int i = 0; i < n; ++i)
        {
            float k = 0, a = 0; for (int c = 0; c < nc; ++c) { const float s = io.getSample (c, i); k = jmax (k, std::abs (sh.tick (c, s))); a = jmax (a, std::abs (s)); } lev = k > lev ? k + (lev - k) * up : k + (lev - k) * dn; const float want = curve (lin2db (lev), x, lim);
            fast = want > fast ? want + (fast - want) * at : want + (fast - want) * rf; slow = want > slow ? want + (slow - want) * at : want + (slow - want) * rs; const float d = .5f * (fast + slow); memo = d + (memo - d) * mu; worst = jmax (worst, d);
            g0 += (tg - g0) * sm; m0 += (tm - m0) * sm; w0 += (tw - w0) * sm; ramp[(size_t) i] = w0 * m0; const float q = 1 + (db2lin (-d) * g0 - 1) * m0; float o = 0; for (int c = 0; c < nc; ++c) { auto& s = io.getWritePointer (c)[i]; s *= q; o = jmax (o, std::abs (s)); } vi = a + (vi - a) * vt; vo = o + (vo - o) * vt;
        }
        float* p[2] { io.getWritePointer (0), nc > 1 ? io.getWritePointer (1) : nullptr };
        over.process (p, nc, n, [&] (int, int i, float s) { const float q = ramp[(size_t) i]; if (q < .001f) return s; const float d = 1 + q * cell.drive, b = cell.bias * q, t = std::tanh (b), y = (std::tanh (s * d + b) - t) / (d * (1 - t * t)); return s + (y - s) * jmin (1.0f, q * 1.5f); });
        if (*hum > .5f) { const double f = *hum > 1.5f ? 60 : 50; for (int i = 0; i < n; ++i) { hp += f / rate; if (hp >= 1) hp -= 1; const float h = (float) (1.6e-4 * std::sin (2 * kPi * hp) + 7e-5 * std::sin (6 * kPi * hp) + 3e-5 * std::sin (10 * kPi * hp)); for (int c = 0; c < nc; ++c) io.getWritePointer (c)[i] += h; } }
        gr = worst; inVu = vi; outVu = vo;
    }
    /** Control position that gives about this much reduction on the loud parts of what the plugin heard. */
    float solve (float want, bool lim) const { const float l = (ear.ready() ? ear.level (.8f) : -20.0f) + 5; float a = 0, b = 100; for (int i = 0; i < 20; ++i) { const float m = (a + b) / 2; (curve (l, m, lim) < want ? a : b) = m; } return (a + b) / 2; }
    float expected() const { return curve ((ear.ready() ? ear.level (.8f) : -20.0f) + 5, get ("pr"), get ("mode") > .5f); }
    float linkGet (int k) const override { return k == vyno::sRatio ? (get ("pr") < 1 ? 1.0f : jlimit (1.0f, 10.0f, expected() / 1.5f)) : k == vyno::sLevel ? linkTrim : vyno::neutral()[(size_t) k]; }
    void linkWrite (uint32_t m, const vyno::Settings& v) override { float mk = linkMake; if (has (m, vyno::sRatio)) { const float r = v[vyno::sRatio]; if (r < 1.05f) { set ("pr", 0); mk = 0; } else { const float g = jlimit (1.5f, 7.0f, r * 1.5f); set ("mode", 0); set ("pr", solve (g, false)); mk = g * .6f; } } if (has (m, vyno::sLevel)) linkTrim = v[vyno::sLevel]; const float base = get ("gain") - lastLink; linkMake = mk; lastLink = linkMake + linkTrim; set ("gain", base + lastLink); }
    void linkLoad (const std::vector<float>& v) override { SpiceProcessor::linkLoad (v); linkMake = linkTrim = lastLink = 0; }
    String vyno (int take, juce::Random& r) override
    {
        static const struct { const char* n; float gr, cure, warm; bool lim; } S[] { { "Steady", 5, 100, 15, false }, { "Gentle", 3, 150, 20, false }, { "Pinned", 8, 70, 15, true }, { "Warm", 4.5f, 120, 45, false }, { "Glue", 2.5f, 200, 10, false } }; const auto& s = S[take % 5]; const bool vox = ear.looksLikeVocal(); const auto c = chain(); float want = s.gr * (vox ? 1.0f : .7f) * (.93f + .14f * r.nextFloat()); String why; if (c.ratio > 1.3f) { want *= .6f; why = " " + c.comps[0] + " already compresses this track, so I share the work and do less."; }
        const float em = jlimit (0.0f, 70.0f, 18 + ear.excess (6500) * 6), q = solve (want, s.lim), mk = jlimit (-6.0f, 18.0f, want * .7f); set ("mode", s.lim ? 1.0f : 0.0f); set ("pr", q); set ("emph", em); set ("cure", s.cure); set ("warm", s.warm); set ("mix", 100); set ("gain", mk); linkMake = linkTrim = lastLink = 0;
        return String (s.n) + (vox ? " vocal" : " mix") + " setting: about " + String (want, 1) + " dB of levelling on the loud parts, " + String (mk, 1) + " dB back with Gain" + (em > 35 ? ", and it listens harder to the treble because this is bright." : ".") + why;
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    Over over; Svf2 sh; std::vector<float> ramp; float fast = 0, slow = 0, memo = 0, lev = 0, lastE = 0, g0 = 1, m0 = 1, w0 = 0, vi = 0, vo = 0, linkMake = 0, linkTrim = 0, lastLink = 0; double hp = 0;
};
} // namespace shx
