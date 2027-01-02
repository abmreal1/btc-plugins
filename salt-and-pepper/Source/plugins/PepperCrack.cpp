// Pepper Crack: harmonic exciter. Takes the top of the sound, grinds new harmonics out of it and sprinkles them back.
#include "Spice.h"
using namespace shx;
static std::vector<PDef> params()
{
    return { pf ("tune", "Tune", 700, 10000, 3000, 2800, "Hz", 0), pf ("crack", "Crack", 0, 100, 35, 0, "%", 0), pf ("amt", "Amount", 0, 100, 25, 0, "%", 0), pf ("col", "Colour", 0, 100, 40, 0, "%", 0), pf ("grit", "Dust", 0, 100, 0, 0, "%", 0), pc ("grind", "Grind", { "Fine", "Medium", "Coarse" }, 1), pf ("in", "Input", -18, 18, 0, 0, "dB"), pf ("out", "Output", -18, 18, 0, 0, "dB"), pb ("solo", "Hear only what's added", false) };
}
static std::vector<Preset> presets()
{
    return { { "Vocal - Air", { { "tune", 6500 }, { "amt", 30 }, { "crack", 30 }, { "grind", 0 } } }, { "Vocal - Presence", { { "tune", 2800 }, { "amt", 28 }, { "crack", 40 } } }, { "Vocal - Tape Breath", { { "tune", 4000 }, { "amt", 32 }, { "col", 75 }, { "grit", 18 } } }, { "Ad-libs - Sizzle", { { "tune", 3500 }, { "amt", 55 }, { "crack", 65 }, { "grind", 2 } } }, { "Hats - Shine", { { "tune", 8000 }, { "amt", 35 }, { "grind", 0 } } }, { "808 - Hear It on Phones", { { "tune", 700 }, { "amt", 60 }, { "crack", 80 }, { "col", 65 }, { "grind", 2 } } }, { "Beat - Wake Up", { { "tune", 4500 }, { "amt", 22 }, { "crack", 30 }, { "grind", 0 } } } };
}
class Crack : public SpiceProcessor
{
public:
    Crack() : SpiceProcessor ("Pepper Crack", params(), presets(), capBits ({ vyno::sSat, vyno::sLevel })) {}
    std::atomic<float>*tune = raw ("tune"), *crack = raw ("crack"), *amt = raw ("amt"), *col = raw ("col"), *grit = raw ("grit"), *grind = raw ("grind"), *in = raw ("in"), *out = raw ("out"), *solo = raw ("solo"); Scope added; std::atomic<float> heat { 0 };
    void prepare (double sr, int block) override { const int st = sr > 80000 ? 2 : 3; over.prepare (st, block); fac = 1 << st; setLatencySamples (over.latency()); const int n = jmax (32, block); r.assign ((size_t) n, {}); hi = sr * fac; for (auto& x : pre) x.reset(); for (auto& x : post) x.reset(); tail.reset(); env[0] = env[1] = nz[0] = nz[1] = 0; now = target(); mono.assign ((size_t) (n * fac), 0); lastT = -1; }
    struct Set { float d, a, c, g, i, o, s, f, k; }; std::vector<Set> r;
    Set target() const { const int k = (int) *grind; static const float soft[] { .55f, 1, 1.9f }; return { db2lin (*crack * .20f) * soft[k], *amt * .01f * (*amt * .01f) * 1.4f + *amt * .01f * .25f, *col * .01f, *grit * .01f, db2lin (*in), db2lin (*out), *solo > .5f ? 0.0f : 1.0f, *tune, (float) k }; }
    void render (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override { for (int at = 0; at < io.getNumSamples(); at += (int) r.size()) { juce::AudioBuffer<float> b (io.getArrayOfWritePointers(), io.getNumChannels(), at, jmin ((int) r.size(), io.getNumSamples() - at)); part (b); } }
    void part (juce::AudioBuffer<float>& io)
    {
        const int n = io.getNumSamples(), nc = io.getNumChannels(); const auto t = target(); const float sm = 1 - coefMs (20, rate); for (int i = 0; i < n; ++i) { auto mv = [&] (float& x, float y) { x += (y - x) * sm; }; mv (now.d, t.d); mv (now.a, t.a); mv (now.c, t.c); mv (now.g, t.g); mv (now.i, t.i); mv (now.o, t.o); mv (now.s, t.s); mv (now.f, t.f); r[(size_t) i] = now; }
        if (std::abs (now.f - lastT) > .5f) { lastT = now.f; pc.set (SvfCoef::HighPass, SvfCoef::warp (now.f, hi), .8, 0); qc.set (SvfCoef::HighPass, SvfCoef::warp (now.f * .9, hi), .7071, 0); tc.set (SvfCoef::LowPass, SvfCoef::warp (jmin (19000.0, rate * .45), hi), .6, 0); } std::fill (mono.begin(), mono.end(), 0.0f); const float up = coefMs (1, hi), dn = coefMs (60, hi); int cnt[2] {}; float peak = 0;
        float* p[2] { io.getWritePointer (0), nc > 1 ? io.getWritePointer (1) : nullptr };
        over.process (p, nc, n, [&] (int c, int i, float x)
        {
            const auto& q = r[(size_t) i]; x *= q.i; const float h = (float) pre[c].tick (pc, x), m = std::abs (h); env[c] = m > env[c] ? m + (env[c] - m) * up : m + (env[c] - m) * dn;
            // part of the drive follows the level, so soft words get harmonics too
            const float u = h * q.d * 3 / (.12f + 2.2f * env[c]), b = q.c * 1.1f, s = std::tanh (u + b) - std::tanh (b); nz[c] = rnd.nextFloat() * 2 - 1; const float y = (float) tail.s[c].tick (tc, post[c].tick (qc, (s * .30f - h * .15f) * (.15f + env[c]) * 1.7f + nz[c] * env[c] * q.g * .5f)) * q.a; mono[(size_t) (cnt[c]++)] += y; peak = jmax (peak, std::abs (y)); return (x * q.s + y) * q.o;
        });
        for (int i = 0; i < n; ++i) { float z = 0; for (int k = 0; k < fac; ++k) z += mono[(size_t) (i * fac + k)]; mono[(size_t) i] = z / (float) (fac * nc); } added.push (mono.data(), nullptr, n); heat = jmax (peak, heat.load() * .96f);
    }
    float linkGet (int k) const override { return k == vyno::sSat ? get ("amt") : k == vyno::sLevel ? get ("out") : vyno::neutral()[(size_t) k]; }
    void linkWrite (uint32_t m, const vyno::Settings& v) override { if (has (m, vyno::sSat)) set ("amt", v[vyno::sSat]); if (has (m, vyno::sLevel)) set ("out", v[vyno::sLevel]); }
    String vyno (int take, juce::Random& q) override
    {
        static const struct { const char* n; float tune, crack, amt, col; int g; } S[] { { "Air", 6500, 30, 32, 30, 0 }, { "Presence", 3000, 40, 28, 45, 1 }, { "Warm edge", 2200, 45, 26, 80, 1 }, { "Crisp", 4500, 60, 38, 25, 2 }, { "Whisper", 8000, 20, 24, 40, 0 } }; const auto& s = S[take % 5]; const float ex = ear.excess (8000), sib = ear.sibShare(); const auto c = chain(); float a = s.amt * jlimit (.35f, 1.5f, 1 - ex * .07f) * (.93f + .14f * q.nextFloat()), t = s.tune; String why; if (ex > 3) why = " It's already bright, so I used less."; else if (ex < -3) why = " It was dull up top, so I added more."; if (sib > .12f && ear.looksLikeVocal()) { a *= .8f; t = jmax (t, 7000.0f); why << " There are strong S sounds, so I worked above them."; } if (c.sat > 15) { a *= .75f; why << " " << c.sats[0] << " already adds warmth here, so I held back."; }
        set ("tune", t); set ("crack", s.crack); set ("amt", a); set ("col", s.col); set ("grind", (float) s.g); set ("grit", 0); set ("in", 0); set ("out", 0); set ("solo", 0); return String (s.n) + " setting: new harmonics above " + String (t / 1000, 1) + " kHz at " + String (juce::roundToInt (a)) + "%." + why + " Press Hear only what's added to check it.";
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    Over over; SvfCoef pc, qc, tc; SvfState pre[2], post[2]; Svf2 tail; juce::Random rnd { 5 }; std::vector<float> mono; Set now {}; double hi = 384000; int fac = 8; float env[2] {}, nz[2] {}, lastT = -1;
};
class Ed : public SpiceEditor
{
public:
    Ed (Crack& c) : SpiceEditor (c, 1000, 580, 44), p (c)
    {
        nameW = 210; header(); plot.r = { 84, 84, 652, 196 }; plot.f0 = 60; plot.lo = -84; plot.hi = -6; plot.f1 = 20000; auto& s = pad ({ 32, 76, 720, 236 }, [this] (Graphics& g, RF r, bool) { g.setOrigin (-32, -76); juce::ignoreUnused (r); view (g); }, {}, "Your sound in grey, what Pepper Crack adds in pink. Drag left or right to tune."); s.down = [this] (const juce::MouseEvent& e) { sp.undo.beginNewTransaction(); sp.set ("tune", plot.f ((float) e.x + 32)); }; s.drag = [this] (const juce::MouseEvent& e) { sp.set ("tune", plot.f ((float) e.x + 32)); }; live.push_back (&s);
        dial ("tune", { 44, 348, 128, 152 }, "Tune", " Hz", false, true); dial ("crack", { 202, 348, 128, 152 }, "Crack", "%", false, true); dial ("amt", { 360, 348, 128, 152 }, "Amount", "%", false, true); dial ("col", { 524, 356, 88, 110 }, "Colour", "%", false).setTooltip ("Left: edgy odd harmonics. Right: rounder even ones"); dial ("grit", { 636, 356, 88, 110 }, "Dust", "%", false).setTooltip ("A little noise that follows the sound"); const char* n[] { "Fine", "Medium", "Coarse" }; for (int i = 0; i < 3; ++i) segment ("grind", i, { 522 + 70.0f * (float) i, 480, 68, 34 }, n[i], [] (Graphics& g, RF r, const String& t, bool on, bool h) { sp::button (g, r, t, on, h, 15); });
        dial ("in", { 794, 330, 80, 102 }, "Input", " dB", true); dial ("out", { 890, 330, 80, 102 }, "Output", " dB", true); toggle ("solo", { 790, 456, 184, 46 }, "Hear what's added", [] (Graphics& g, RF r, const String& t, bool on, bool h) { sp::button (g, r, t, on, h); }); auto& mill = pad ({ 776, 78, 212, 236 }, [this] (Graphics& g, RF r, bool) { const float h = jlimit (0.0f, 1.0f, p.heat.load() * 9); ph += .8f; sp::shaker (g, { r.getX() + 6, r.getY() + 20, 118, 206 }, true, .8f, 1 + .2f * h, std::sin (ph) * .07f * h - .04f); sp::shaker (g, { r.getX() + 92, r.getY() + 34, 110, 192 }, false, .8f, 1, .06f); }); mill.setInterceptsMouseClicks (false, false); live.push_back (&mill); open();
    }
    void view (Graphics& g) { sp::screen (g, { 32, 76, 720, 236 }); plot.grid (g, 13, 18, sp::steel); a.feed (sp.scopeIn, sp.rate, 12, .25f, false); b.feed (p.added, sp.rate, 12, .25f, false); a.draw (g, plot, -84, -6, sp::steel, true); b.draw (g, plot, -84, -6, sp::pink, true); const float x = plot.x (p.tune->load()); g.setColour (sp::blush); g.drawLine (x, plot.r.getY(), x, plot.r.getBottom(), 2); g.fillEllipse (x - 7, plot.r.getY() - 2, 14, 14); }
    void skin (Graphics& g) override { sp::panel (g, { 16, 64, 752, 478 }, false, 77); sp::panel (g, { 780, 64, 204, 478 }, true, 78); sp::drift (g, 766, 540, 150, 30, true, 1, 2); sp::drift (g, 18, 540, 170, 26, true, -1, 3); sp::drift (g, 982, 540, 190, 30, false, 1, 6); }
    Crack& p; Plot plot; Trace a, b; float ph = 0;
};
juce::AudioProcessorEditor* Crack::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Crack(); }
