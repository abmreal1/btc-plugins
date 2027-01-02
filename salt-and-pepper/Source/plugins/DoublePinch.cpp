// Double Pinch: four extra "takes" made from one. Each voice has its own delay, pitch, drift, place and level.
#include "Spice.h"
using namespace shx;
static constexpr int NV = 4;
static std::vector<PDef> params()
{
    std::vector<PDef> p; const float pan[] { -85, 85, -45, 45 }, ms[] { 14, 21, 29, 37 }, ct[] { 7, -7, -12, 11 };
    for (int i = 0; i < NV; ++i) { const String a = "v" + String (i + 1), n = "Voice " + String (i + 1) + " "; p.push_back (pb (a + "on", n + "On", i < 2)); p.push_back (pf (a + "l", n + "Level", -36, 6, i < 2 ? -6.0f : -10.0f, -10, "dB")); p.push_back (pf (a + "p", n + "Pan", -100, 100, pan[i], 0, "", 0)); p.push_back (pf (a + "d", n + "Delay", 0, 80, ms[i], 25, "ms")); p.push_back (pf (a + "t", n + "Detune", -50, 50, ct[i], 0, "ct", 0)); }
    p.push_back (pf ("direct", "Original", -60, 6, 0, -9, "dB")); p.push_back (pf ("dbl", "Doubles", -60, 6, 0, -9, "dB")); p.push_back (pf ("drift", "Drift", 0, 30, 5, 8, "ct", 0)); p.push_back (pf ("speed", "Drift Speed", .05f, 6, .6f, 1, "Hz", 2)); p.push_back (pf ("fb", "Feedback", 0, 70, 0, 0, "%", 0)); p.push_back (pf ("lc", "Low Cut", 20, 2000, 180, 200, "Hz", 0)); p.push_back (pf ("hc", "High Cut", 1000, 20000, 12000, 7000, "Hz", 0)); p.push_back (pf ("spread", "Spread", 0, 100, 100, 0, "%", 0)); p.push_back (pf ("out", "Output", -18, 12, 0, 0, "dB")); return p;
}
static std::vector<Preset> presets()
{
    return { { "Vocal - Natural Double", { { "dbl", -4 }, { "drift", 6 } } }, { "Vocal - Wide Hook", { { "v3on", 1 }, { "v4on", 1 }, { "v1p", -100 }, { "v2p", 100 }, { "drift", 8 } } }, { "Vocal - Tight Thicken", { { "v1p", -25 }, { "v2p", 25 }, { "v1d", 9 }, { "v2d", 13 }, { "v1t", 5 }, { "v2t", -5 }, { "dbl", -3 } } }, { "Ad-libs - Off to the Sides", { { "direct", -14 }, { "v1p", -100 }, { "v2p", 100 }, { "v1d", 18 }, { "v2d", 31 }, { "lc", 400 } } }, { "Stack - Four Takes", { { "v3on", 1 }, { "v4on", 1 }, { "v3l", -7 }, { "v4l", -7 }, { "drift", 12 }, { "speed", .9f } } }, { "Guitar - Left and Right", { { "direct", -60 }, { "v1p", -100 }, { "v2p", 100 }, { "v1d", 1 }, { "v2d", 19 }, { "v1t", 0 }, { "v2t", 6 }, { "v1l", 0 }, { "v2l", 0 }, { "lc", 60 } } }, { "Synth - Swirl", { { "v3on", 1 }, { "v4on", 1 }, { "drift", 20 }, { "speed", 1.6f }, { "fb", 30 } } } };
}
/** Delay line whose read point slides to change pitch. When it runs out of room it hops back to a spot where the wave lines up, and fades across. */
struct Voice
{
    std::vector<float> b; int w = 0, mask = 0, fade = 0, fadeLen = 1; double sr = 48000, off = 0, old = 0, win = 1, ph = 0, wander = 0, aim = 0; juce::Random r;
    void prepare (double s, int seed) { sr = s; int n = 1; while (n < (int) (s * .16)) n <<= 1; b.assign ((size_t) n, 0); mask = n - 1; w = 0; win = s * .020; off = win * .5; fade = 0; fadeLen = (int) (s * .018); r.setSeed (seed); ph = seed * .27; wander = aim = 0; }
    float at (double d) const { const int i = (int) d; const float f = (float) (d - i); auto g = [&] (int k) { return b[(size_t) ((w - k) & mask)]; }; const float a = g (i - 1), x = g (i), y = g (i + 1), z = g (i + 2); return x + .5f * f * (y - a + f * (2 * a - 5 * x + 4 * y - z + f * (3 * (x - y) + z - a))); }
    void hop (double base, double to)
    {
        const int span = (int) (sr * .0045), from = (int) (base + off); double best = -1e9; int pick = 0;
        for (int s = -span; s <= span; s += 2) { const int t = (int) (base + to) + s; if (t < 4) continue; double xy = 0, yy = 1e-9; for (int k = 0; k < 96; ++k) { const float p = b[(size_t) ((w - from - k * 5) & mask)], q = b[(size_t) ((w - t - k * 5) & mask)]; xy += p * q; yy += q * q; } const double c = xy / std::sqrt (yy); if (c > best) { best = c; pick = s; } }
        old = off; off = to + pick; fade = fadeLen;
    }
    float tick (float in, double delay, double cents, double drift, double hz)
    {
        w = (w + 1) & mask; b[(size_t) w] = in; ph += hz / sr; if (ph >= 1) { ph -= 1; aim = r.nextDouble() * 2 - 1; } wander += (aim - wander) * hz * 3 / sr;
        // the sliding window averages half its length, so that is taken off the delay
        const double ct = cents + drift * (.65 * std::sin (2 * kPi * ph) + .5 * wander), mv = -ct * .00057762265 * (1 + ct * .000288811), base = jmax (0.0, delay - win * .5 - sr * .002) + sr * .002 + 4; off += mv; if (fade > 0) old += mv;
        const double m = sr * .0055; if (fade == 0) { if (off < 0) hop (base, win - m); else if (off > win) hop (base, m); } float y = at (base + jmax (-sr * .0015, off)); if (fade > 0) { const float t = .5f - .5f * std::cos ((float) kPi * (float) fade / (float) fadeLen); y = y * (1 - t) + at (base + jmax (-sr * .0015, old)) * t; --fade; } return y;
    }
};
class Pinch : public SpiceProcessor
{
public:
    Pinch() : SpiceProcessor ("Double Pinch", params(), presets(), capBits ({ vyno::sLevel })) { for (int i = 0; i < NV; ++i) { const String a = "v" + String (i + 1); on[i] = raw (a + "on"); lv[i] = raw (a + "l"); pn[i] = raw (a + "p"); dl[i] = raw (a + "d"); dt[i] = raw (a + "t"); } }
    std::atomic<float>*on[NV], *lv[NV], *pn[NV], *dl[NV], *dt[NV], *direct = raw ("direct"), *dbl = raw ("dbl"), *drift = raw ("drift"), *speed = raw ("speed"), *fb = raw ("fb"), *lc = raw ("lc"), *hc = raw ("hc"), *spread = raw ("spread"), *out = raw ("out"); std::atomic<float> heard[NV] {};
    static float off (float db) { return db <= -59.5f ? 0.0f : db2lin (db); }
    void prepare (double sr, int) override { for (int i = 0; i < NV; ++i) { vs[i].prepare (sr, i + 3); g[i][0] = g[i][1] = 0; ds[i] = *dl[i] * .001 * sr; back[i] = 0; } lo.reset(); hi.reset(); dg = off (*direct); og = db2lin (*out); }
    double getTailLengthSeconds() const override { return *fb > 1 ? .6 : .11; }
    void render (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
    {
        const int n = io.getNumSamples(), nc = io.getNumChannels(); lo.set (SvfCoef::HighPass, *lc, .7071, 0, rate); hi.set (SvfCoef::LowPass, *hc, .7071, 0, rate); const float sm = 1 - coefMs (20, rate), dm = 1 - coefMs (90, rate), td = off (*direct), to = db2lin (*out), all = off (*dbl), sp = *spread * .01f, f = *fb * .01f; float t[NV][2], pk[NV] {}; 
        for (int i = 0; i < NV; ++i) { const float q = *on[i] > .5f ? off (jmax (-59.0f, lv[i]->load())) * all : 0.0f, a = (*pn[i] * .01f * sp + 1) * (float) kPi / 4; t[i][0] = nc > 1 ? q * std::cos (a) : q * .7071f; t[i][1] = q * std::sin (a); }
        for (int k = 0; k < n; ++k)
        {
            const float l = io.getSample (0, k), r = nc > 1 ? io.getSample (1, k) : l; dg += (td - dg) * sm; og += (to - og) * sm; const float m = hi.tick (0, lo.tick (0, (l + r) * .5f)); float y[2] { l * dg, r * dg };
            for (int i = 0; i < NV; ++i) { ds[i] += (*dl[i] * .001 * rate - ds[i]) * dm; for (int c = 0; c < 2; ++c) g[i][c] += (t[i][c] - g[i][c]) * sm; const float v = vs[i].tick (m + softClip (back[i]) * f, ds[i], *dt[i], *drift, *speed * (1 + .17 * i)); back[i] = v; y[0] += v * g[i][0]; y[1] += v * g[i][1]; pk[i] = jmax (pk[i], std::abs (v) * (g[i][0] + g[i][1])); }
            io.setSample (0, k, y[0] * og); if (nc > 1) io.setSample (1, k, y[1] * og);
        }
        for (int i = 0; i < NV; ++i) heard[i] = jmax (pk[i], heard[i].load() * .93f);
    }
    float linkGet (int k) const override { return k == vyno::sLevel ? get ("out") : vyno::neutral()[(size_t) k]; }
    void linkWrite (uint32_t m, const vyno::Settings& v) override { if (has (m, vyno::sLevel)) set ("out", v[vyno::sLevel]); }
    int linkRole() const override { return ear.ready() && ear.looksLikeVocal() ? (int) vyno::Backing : SuiteProcessor::linkRole(); }
    String vyno (int take, juce::Random& r) override
    {
        static const struct { const char* n; int voices; float pan, ct, dr, dbl, d0, step; } S[] { { "Natural double", 2, 70, 7, 6, -4, 13, 8 }, { "Wide hook", 4, 100, 10, 8, -1, 15, 8 }, { "Tight thicken", 2, 28, 5, 4, -3, 8, 5 }, { "Big stack", 4, 90, 13, 12, 0, 18, 9 }, { "Ghost", 2, 100, 9, 10, -10, 24, 11 } }; const auto& s = S[take % 5]; const bool vox = ear.looksLikeVocal(); const auto c = chain(); auto j = [&] (float a) { return 1 + (r.nextFloat() * 2 - 1) * a; }; const float wide = ear.width(), ease = wide > .35f ? 3.0f : 0.0f, cut = vox ? 220.0f : 300.0f, top = jlimit (5000.0f, 16000.0f, 12000 - ear.excess (7000) * 700);
        for (int i = 0; i < NV; ++i) { const String a = "v" + String (i + 1); const float sgn = i % 2 ? 1.0f : -1.0f, in = i < 2 ? 1.0f : .5f; set (a + "on", i < s.voices ? 1.0f : 0.0f); set (a + "p", sgn * s.pan * in); set (a + "d", (s.d0 + s.step * (float) i) * j (.08f)); set (a + "t", (i == 0 || i == 3 ? 1.0f : -1.0f) * s.ct * (i < 2 ? 1.0f : 1.4f) * j (.12f)); set (a + "l", i < 2 ? -6.0f : -9.0f); } set ("dbl", s.dbl - ease); set ("direct", 0); set ("drift", s.dr); set ("speed", .6f); set ("fb", 0); set ("lc", cut); set ("hc", top); set ("spread", 100); set ("out", 0);
        return String (s.n) + ": " + String (s.voices) + " extra takes, " + String ((int) s.pan) + "% to the sides, lows kept out below " + String ((int) cut) + " Hz." + (ease > 0 ? " This track is already wide, so the doubles sit lower." : "") + (c.names.contains ("CataTune") ? " Keep CataTune before this, so the doubles copy the tuned vocal." : "");
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    Voice vs[NV]; Svf2 lo, hi; float g[NV][2] {}, back[NV] {}, dg = 1, og = 1; double ds[NV] {};
};
class Ed : public SpiceEditor
{
public:
    Ed (Pinch& q) : SpiceEditor (q, 1120, 620, 63), p (q)
    {
        nameW = 205; header(); auto& s = pad ({ 32, 78, 470, 330 }, [this] (Graphics& g, RF r, bool) { stage (g, r); }, {}, "Drag a take: left and right is pan, up and down is delay. Double-click switches it on or off."); s.setMouseCursor (juce::MouseCursor::DraggingHandCursor); live.push_back (&s);
        s.down = [this] (const juce::MouseEvent& e) { sp.undo.beginNewTransaction(); hold = -1; float best = 46; for (int i = 0; i < NV; ++i) { const auto c = spot (i); const float d = c.getDistanceFrom (e.position); if (d < best) { best = d; hold = i; } } }; s.drag = [this] (const juce::MouseEvent& e) { if (hold < 0) return; const String a = "v" + String (hold + 1); sp.set (a + "p", jlimit (-100.0f, 100.0f, (e.position.x - 235) / 195 * 100)); sp.set (a + "d", jlimit (0.0f, 80.0f, (e.position.y - 78) / 200 * 80)); }; s.dbl = [this] (const juce::MouseEvent&) { if (hold >= 0) { const String a = "v" + String (hold + 1); sp.set (a + "on", sp.get (a + "on") > .5f ? 0.0f : 1.0f); } };
        for (int i = 0; i < NV; ++i)
        {
            const String a = "v" + String (i + 1); const float y = 82 + 81.0f * (float) i; toggle (a + "on", { 536, y + 8, 62, 58 }, String (i + 1), [i] (Graphics& g, RF r, const String& t, bool on, bool h) { sp::led (g, r.getX() + 12, r.getCentreY(), 6, on); text (g, t, r.withTrimmedLeft (22), round_ (30), on ? (i % 2 ? juce::Colours::white : Colour (0xffc9ab8c)) : h ? sp::blush : sp::ash); });
            dial (a + "l", { 618, y, 62, 80 }, "Level", " dB", false); dial (a + "p", { 738, y, 62, 80 }, "Pan", "", false); dial (a + "d", { 858, y, 62, 80 }, "Delay", " ms", false); dial (a + "t", { 978, y, 62, 80 }, "Detune", " ct", false);
        }
        struct D { const char *id, *cap, *suf; }; const D d[] { { "direct", "Original", " dB" }, { "dbl", "Doubles", " dB" }, { "spread", "Spread", "%" }, { "drift", "Drift", " ct" }, { "speed", "Speed", " Hz" }, { "fb", "Feedback", "%" }, { "lc", "Low cut", " Hz" }, { "hc", "High cut", " Hz" }, { "out", "Output", " dB" } }; for (int i = 0; i < 9; ++i) dial (d[i].id, { 46 + 117.0f * (float) i, 452, 90, 112 }, d[i].cap, d[i].suf, true); open();
    }
    juce::Point<float> spot (int i) const { return { 235 + p.pn[i]->load() * 1.95f, 78 + p.dl[i]->load() * 2.5f }; }
    void stage (Graphics& g, RF r)
    {
        sp::screen (g, r, 14); for (int k = 0; k <= 4; ++k) { const float y = 78 + 50.0f * (float) k; g.setColour (juce::Colours::white.withAlpha (.10f)); g.drawLine (40, y, 430, y, 1); text (g, String (k * 20) + " ms", { 430, y - 9, 38, 18 }, sans (12), sp::ash); } g.setColour (juce::Colours::white.withAlpha (.16f)); g.drawLine (235, 20, 235, 284, 1); text (g, "L", { 14, 296, 24, 26 }, round_ (18), sp::steel); text (g, "R", { 432, 296, 24, 26 }, round_ (18), sp::steel); text (g, "Early at the top, late at the bottom", { 60, 298, 350, 22 }, sans (14), sp::ash);
        { const float m = jlimit (0.0f, 1.0f, .35f + Pinch::off (p.direct->load())); g.setColour (sp::pink.withAlpha (.2f * m)); g.fillEllipse (205, 12, 60, 60); g.setColour (sp::pink); g.drawEllipse (211, 18, 48, 48, 2.4f); text (g, "You", { 205, 30, 60, 24 }, round_ (17), juce::Colours::white); }
        for (int k = NV; --k >= 0;) { const auto c = spot (k); const bool on = p.on[k]->load() > .5f; const float a = on ? 1.0f : .28f, h = jlimit (0.0f, 1.0f, p.heard[k].load() * 2); g.setColour (sp::pink.withAlpha (a * .35f)); g.drawLine (235, 42, c.x, c.y, 1.6f); if (on) { const float q = 30 + 16 * h; g.setGradientFill ({ sp::pink.withAlpha (.22f + .4f * h), c.x, c.y, sp::pink.withAlpha (0.0f), c.x + q, c.y, true }); g.fillEllipse (c.x - q, c.y - q, q * 2, q * 2); } juce::Graphics::ScopedSaveState ss (g); if (! on) g.beginTransparencyLayer (.32f); sp::shaker (g, { c.x - 27, c.y - 35, 54, 68 }, k % 2 == 0, .8f, 1 + h * .4f); if (! on) g.endTransparencyLayer(); g.setColour (Colour (0xff0b0b0d)); g.fillEllipse (c.x + 12, c.y + 14, 20, 20); g.setColour (on ? sp::pink : sp::ash); g.drawEllipse (c.x + 12, c.y + 14, 20, 20, 1.6f); text (g, String (k + 1), { c.x + 12, c.y + 14, 20, 20 }, sans (14).boldened(), juce::Colours::white); }
    }
    void skin (Graphics& g) override { sp::panel (g, { 16, 64, 1088, 358 }, false, 51); sp::panel (g, { 16, 434, 1088, 146 }, true, 52); for (int i = 1; i < NV; ++i) { g.setColour (juce::Colours::white.withAlpha (.08f)); g.fillRect (530.0f, 79 + 81.0f * (float) i, 550.0f, 1.2f); } sp::drift (g, 18, 578, 150, 14, true, -1, 4); sp::drift (g, 1102, 578, 170, 16, false, 1, 5); }
    Pinch& p; int hold = -1;
};
juce::AudioProcessorEditor* Pinch::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Pinch(); }
