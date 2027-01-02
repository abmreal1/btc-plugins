// Salt Shaker: one big knob. Three-band up/down compression into a soft clipper, with four flavours of tuning.
#include "Spice.h"
using namespace shx;
static const juce::StringArray modes { "Pinch", "Dash", "Shake", "Crust" };
static std::vector<PDef> params()
{
    return { pf ("amt", "Amount", 0, 100, 30, 0, "%", 0), pc ("mode", "Flavour", modes, 0), pf ("low", "Low", -6, 6, 0, 0, "dB"), pf ("high", "High", -6, 6, 0, 0, "dB"), pf ("mix", "Mix", 0, 100, 100, 0, "%", 0), pf ("out", "Output", -18, 12, 0, 0, "dB"), pb ("match", "Level Match", true) };
}
static std::vector<Preset> presets()
{
    return { { "Vocal - Just a Pinch", { { "amt", 28 }, { "mode", 0 }, { "high", 1 } } }, { "Vocal - Up Front", { { "amt", 55 }, { "mode", 2 }, { "low", -1 } } }, { "Ad-libs - Crispy", { { "amt", 75 }, { "mode", 2 }, { "low", -4 }, { "high", 2 } } }, { "808 - Thick", { { "amt", 60 }, { "mode", 3 }, { "low", 1.5f }, { "high", -1 } } }, { "Drums - Crunch", { { "amt", 65 }, { "mode", 3 }, { "mix", 60 } } }, { "Beat - Glue", { { "amt", 35 }, { "mode", 0 } } }, { "Beat - Smile", { { "amt", 45 }, { "mode", 1 } } }, { "Master - Loud", { { "amt", 50 }, { "mode", 1 }, { "match", 0 } } } };
}
/** Per flavour, per band: threshold, ratio down, max lift of quiet parts, make-up, attack, release. Then drive into the clipper. */
struct Flavour { struct B { float thr, ratio, lift, gain, at, rel; } b[3]; float drive, odd; };
static const Flavour flavours[4] {
    { { { -18, 2.0f, 2, 7.0f, 25, 160 },  { -18, 2.0f, 3, 7.0f, 15, 140 },  { -24, 2.0f, 3, 7.5f, 6, 90 } },  1.5f, 0 },
    { { { -20, 2.5f, 3, 11.5f, 18, 130 }, { -18, 2.0f, 2, 6.5f, 12, 120 },  { -26, 2.2f, 5, 11.5f, 4, 80 } }, 3.0f, .06f },
    { { { -20, 2.5f, 2, 8.0f, 12, 110 },  { -22, 3.0f, 5, 13.5f, 4, 90 },   { -26, 2.5f, 4, 11.0f, 2, 70 } }, 5.0f, .12f },
    { { { -20, 3.0f, 4, 14.5f, 10, 100 }, { -22, 3.3f, 5, 13.0f, 3, 80 },   { -26, 3.0f, 5, 11.0f, 2, 60 } }, 7.0f, .22f } };

class Salt : public SpiceProcessor
{
public:
    Salt() : SpiceProcessor ("Salt Shaker", params(), presets(), capBits ({ vyno::sSat, vyno::sLevel })) {}
    std::atomic<float>*amt = raw ("amt"), *mode = raw ("mode"), *low = raw ("low"), *high = raw ("high"), *mix = raw ("mix"), *out = raw ("out"), *match = raw ("match");
    std::atomic<float> shake { 0 }; std::atomic<float> bandGain[3] {};
    void prepare (double sr, int block) override
    {
        over.prepare (2, block); setLatencySamples (over.latency()); x1.set (180, sr); x2.set (3200, sr); for (auto* x : { &x1, &x2, &ap }) for (auto& c : { 0, 1 }) for (auto& s : { 0, 1 }) { x->l[c][s].reset(); x->h[c][s].reset(); } ap.set (3200, sr);
        for (auto& e : env) e = 0; for (auto& q : gr) q = 0; a = *amt * .01f; w = *mix * .01f; lo = db2lin (*low); hi = db2lin (*high); og = db2lin (*out); dr = 1; ei = eo = 0; heard = 0; mg = 1; ramp.assign ((size_t) jmax (32, block), 0);
    }
    void render (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override { for (int at = 0; at < io.getNumSamples(); at += (int) ramp.size()) { juce::AudioBuffer<float> b (io.getArrayOfWritePointers(), io.getNumChannels(), at, jmin ((int) ramp.size(), io.getNumSamples() - at)); part (b); } }
    void part (juce::AudioBuffer<float>& io)
    {
        const int n = io.getNumSamples(), nc = io.getNumChannels(); const auto& f = flavours[jlimit (0, 3, (int) *mode)]; const float ta = *amt * .01f, tw = *mix * .01f, tl = db2lin (*low), th = db2lin (*high), sm = 1 - coefMs (20, rate), det = coefMs (4, rate), up = coefMs (.3, rate);
        float ca[3], cr[3]; for (int k = 0; k < 3; ++k) { ca[k] = coefMs (f.b[k].at, rate); cr[k] = coefMs (f.b[k].rel, rate); } double si = 0, so = 0; float moved = 0;
        for (int i = 0; i < n; ++i)
        {
            a += (ta - a) * sm; w += (tw - w) * sm; lo += (tl - lo) * sm; hi += (th - hi) * sm; dr += (f.drive - dr) * sm; odd += (f.odd - odd) * sm; ramp[(size_t) i] = a * w; float b[3][2] {}; const float wet = a * w;
            for (int c = 0; c < nc; ++c) { const float x = io.getSample (c, i); si += (double) x * x; float r; x1.split (c, x, b[0][c], r); b[0][c] = ap.allpass (c, b[0][c]); x2.split (c, r, b[1][c], b[2][c]); }
            float y[2] {};
            for (int k = 0; k < 3; ++k)
            {
                const auto& p = f.b[k]; const float l = jmax (std::abs (b[k][0]), std::abs (b[k][1])); env[k] = l > env[k] ? l + (env[k] - l) * up : l + (env[k] - l) * det; const float d = lin2db (env[k]);
                // quiet parts come up, but not the noise floor
                const float lift = p.lift * jlimit (0.0f, 1.0f, (p.thr - d) / 12) * jlimit (0.0f, 1.0f, (d + 62) / 14), want = compCurve (d, p.thr, p.ratio, 10) + lift; gr[k] = want + (gr[k] - want) * (want < gr[k] ? ca[k] : cr[k]);
                const float g = db2lin ((gr[k] + p.gain) * wet) * (k == 0 ? lo : k == 2 ? hi : 1.0f); moved = jmax (moved, std::abs (gr[k])); for (int c = 0; c < nc; ++c) y[c] += b[k][c] * g;
            }
            for (int c = 0; c < nc; ++c) io.setSample (c, i, y[c]);
        }
        for (int k = 0; k < 3; ++k) bandGain[k] = gr[k];
        float* p[2] { io.getWritePointer (0), nc > 1 ? io.getWritePointer (1) : nullptr };
        over.process (p, nc, n, [&] (int, int i, float x) { const float q = ramp[(size_t) i], d = 1 + dr * q * .35f, bias = odd * q, s = (std::tanh (x * d + bias) - std::tanh (bias)) / std::pow (d, .2f); x += (s - x) * jmin (1.0f, q * 1.6f); const float m = std::abs (x); if (m > .72f) { const float c = std::copysign (.72f + .24f * std::tanh ((m - .72f) / .24f), x); x += (c - x) * jmin (1.0f, q * 6); } return x; });
        for (int c = 0; c < nc; ++c) { auto* x = io.getReadPointer (c); for (int i = 0; i < n; ++i) so += (double) x[i] * x[i]; }
        // level match: compares power going in and out. Averages quickly at first, then over about two seconds.
        if (si / (n * nc) > 1e-7) { heard += n / rate; const double k = std::exp (-n / (jlimit (.05, 2.0, heard) * rate)); ei = si + (ei - si) * k; eo = so + (eo - so) * k; } const float want = *match > .5f && eo > 1e-9 && ei > 1e-9 ? jlimit (.05f, 2.0f, (float) std::sqrt (ei / eo)) : 1.0f, tg = want; const float gk = 1 - coefMs (heard < .5 ? 15 : 120, rate), to = db2lin (*out);
        for (int i = 0; i < n; ++i) { mg += (tg - mg) * gk; og += (to - og) * sm; for (int c = 0; c < nc; ++c) io.getWritePointer (c)[i] *= mg * og; } shake = jmax (moved * a, shake.load() * .9f);
    }
    float linkGet (int k) const override { return k == vyno::sSat ? get ("amt") : k == vyno::sLevel ? get ("out") : vyno::neutral()[(size_t) k]; }
    void linkWrite (uint32_t m, const vyno::Settings& v) override { if (has (m, vyno::sSat)) set ("amt", v[vyno::sSat]); if (has (m, vyno::sLevel)) set ("out", v[vyno::sLevel]); }
    String vyno (int take, juce::Random& r) override
    {
        static const struct { const char* n; float amt; int mode; } V[] { { "Natural", 30, 0 }, { "Up front", 52, 2 }, { "Airy", 42, 1 }, { "Dense", 64, 3 }, { "Barely there", 16, 0 } }, M[] { { "Glue", 30, 0 }, { "Smile", 42, 1 }, { "Loud", 58, 3 }, { "Forward", 45, 2 }, { "Barely there", 16, 0 } };
        const bool vox = ear.looksLikeVocal(); const auto& s = (vox ? V : M)[take % 5]; const auto c = chain(); float am = s.amt * (1 + (r.nextFloat() - .5f) * .16f); String why; if (ear.crest() < 9) { am *= .7f; why = " It's already squashed, so I went easy."; } else if (ear.crest() > 17) am *= 1.15f; if (c.sat > 15 || c.ratio > 3) { am *= .7f; const auto& who = c.sat > 15 ? c.sats : c.comps; why << " " << who[0] << " is already working on this track, so I held back."; }
        const float l = jlimit (-3.0f, 3.0f, -ear.excess (vox ? 200 : 80) * .4f), h = jlimit (-3.0f, 3.0f, -ear.excess (8000) * .4f); set ("amt", am); set ("mode", (float) s.mode); set ("low", l); set ("high", h); set ("mix", 100); set ("match", 1);
        return String (s.n) + (vox ? " vocal" : " mix") + " setting: " + modes[s.mode] + " at " + String (juce::roundToInt (am)) + "%, low " + String (l, 1) + " dB, high " + String (h, 1) + " dB. Level Match is on, so you hear the tone and not just more volume." + why;
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    LR4 x1, x2, ap; Over over; std::vector<float> ramp; float env[3] {}, gr[3] {}, a = 0, w = 1, lo = 1, hi = 1, og = 1, dr = 1, odd = 0, mg = 1; double ei = 0, eo = 0, heard = 0;
};
class Ed : public SpiceEditor
{
public:
    Ed (Salt& s) : SpiceEditor (s, 940, 560, 5), p (s)
    {
        header(); auto& hero = pad ({ 26, 70, 330, 440 }, [this] (Graphics& g, RF r, bool) { const float a = p.amt->load() * .01f, t = jlimit (0.0f, 1.0f, p.shake.load() / 9); const float s2 = std::sin (phase) * .05f * t; const bool pep = (int) p.mode->load() > 1; sp::shaker (g, r.reduced (18, 12), pep, .12f + .86f * a, 1.0f + .25f * t, s2); juce::Random q ((int) (phase * 9)); g.setColour (pep ? Colour (0xff8a705a) : juce::Colours::white); for (int i = 0; i < (int) (t * a * 26); ++i) g.fillRect (r.getX() + 20 + q.nextFloat() * (r.getWidth() - 40), r.getY() + 4 + q.nextFloat() * 90, 2.6f, 2.6f); phase += .9f; }, {}, "Fills up with the Amount knob"); hero.setInterceptsMouseClicks (false, false); live.push_back (&hero);
        dial ("amt", { 400, 84, 300, 300 }, "", "%", false, true); auto& num = pad ({ 470, 372, 160, 34 }, [this] (Graphics& g, RF r, bool) { text (g, String (juce::roundToInt (p.amt->load())) + "%", r, round_ (30), sp::pink); }); num.setInterceptsMouseClicks (false, false); watch (num, p.amt);
        static const char* tip[] { "Clean glue: gentle on everything", "Brighter and fuller: lifts lows and air", "Forward and busy: pushes the middle", "Hot and crunchy: the heaviest drive" };
        for (int i = 0; i < 4; ++i) { auto& b = segment ("mode", i, { 392 + 80.0f * (float) i, 422, 76, 66 }, modes[i], [] (Graphics& g, RF r, const String& s2, bool on, bool h) { sp::led (g, r.getCentreX(), r.getY() + 18, 8, on); text (g, s2, r.withTrimmedTop (34), round_ (20), on ? sp::blush : h ? juce::Colours::white : sp::steel); }); b.setTooltip (tip[i]); }
        dial ("low", { 754, 92, 72, 92 }, "Low", " dB", true); dial ("high", { 838, 92, 72, 92 }, "High", " dB", true); dial ("mix", { 754, 210, 72, 92 }, "Mix", "%", true); dial ("out", { 838, 210, 72, 92 }, "Output", " dB", true); toggle ("match", { 758, 320, 148, 38 }, "Level match", [] (Graphics& g, RF r, const String& s2, bool on, bool h) { sp::button (g, r, s2, on, h); });
        auto& b = pad ({ 752, 372, 162, 112 }, [this] (Graphics& g, RF r, bool) { sp::screen (g, r); static const char* n[] { "Low", "Mid", "High" }; for (int k = 0; k < 3; ++k) { const float x = r.getX() + 14 + 48.0f * (float) k, v = jlimit (-12.0f, 12.0f, p.bandGain[k].load()) / 12 * 34, y = r.getY() + 48; g.setColour (Colour (0xff36363b)); g.fillRect (x, y, 38.0f, 1.5f); g.setColour (v < 0 ? sp::pink : sp::salt); g.fillRoundedRectangle (x + 6, v < 0 ? y : y - v, 26, jmax (1.5f, std::abs (v)), 2); text (g, n[k], { x, r.getBottom() - 24, 38, 18 }, sans (13), sp::steel); } }, {}, "What each band is doing: pink turns down, white lifts up"); live.push_back (&b); open();
    }
    void skin (Graphics& g) override { sp::panel (g, { 16, 64, 704, 458 }, false, 21); sp::panel (g, { 736, 64, 188, 458 }, true, 8); sp::drift (g, 18, 520, 150, 70, false, -1, 3); sp::drift (g, 718, 520, 150, 26, true, 1, 4); sp::drift (g, 922, 520, 120, 24, false, 1, 9); }
    Salt& p; float phase = 0;
};
juce::AudioProcessorEditor* Salt::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Salt(); }
