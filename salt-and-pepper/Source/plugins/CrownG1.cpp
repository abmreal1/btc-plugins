// Crown G1: compressor and expander with a curve you can drag. Ratio above 1 compresses, below 1 opens up.
#include "Crown.h"
using namespace shx;
static std::vector<PDef> params()
{
    return { pf ("thr", "Threshold", -60, 0, 0, 0, "dB"), pf ("ratio", "Ratio", .5f, 50, 4, 4, ":1", 2), pf ("knee", "Knee", 0, 24, 6, 0, "dB"), pf ("att", "Attack", .01f, 500, 5, 15, "ms", 2), pf ("rel", "Release", 5, 2000, 80, 150, "ms", 0), pf ("pdr", "Program Release", 0, 100, 40, 0, "%", 0), pf ("make", "Makeup", -18, 30, 0, 0, "dB"), pc ("ref", "Reference", { "Low", "Peak" }, 0), pc ("det", "Detector", { "Peak", "RMS" }, 0), pc ("kt", "Key Filter", { "Off", "High pass", "Low pass", "Bell" }, 0), pf ("kf", "Key Frequency", 20, 16000, 120, 800, "Hz", 0), pc ("sc", "Sidechain", { "Internal", "External" }, 0), pf ("mix", "Mix", 0, 100, 100, 0, "%", 0), pf ("out", "Output", -24, 24, 0, 0, "dB") };
}
static std::vector<Preset> presets()
{
    return { { "Vocal - Control", { { "thr", -22 }, { "ratio", 4 }, { "att", 6 }, { "rel", 90 }, { "make", 5 } } }, { "Vocal - Fast Catch", { { "thr", -18 }, { "ratio", 8 }, { "att", .8f }, { "rel", 50 }, { "make", 3 }, { "knee", 3 } } }, { "Vocal - Ignore the Lows", { { "thr", -26 }, { "ratio", 3 }, { "kt", 1 }, { "kf", 180 }, { "make", 5 } } }, { "Drums - Punch", { { "thr", -20 }, { "ratio", 4 }, { "att", 30 }, { "rel", 70 }, { "make", 5 }, { "pdr", 60 } } }, { "Drums - More Hit (expand)", { { "thr", -20 }, { "ratio", .7f }, { "att", .5f }, { "rel", 90 }, { "make", -4 } } }, { "808 - Steady", { { "thr", -18 }, { "ratio", 3 }, { "att", 20 }, { "rel", 160 }, { "det", 1 }, { "make", 4 } } }, { "Beat - Duck to Vocal (sidechain)", { { "thr", -34 }, { "ratio", 2 }, { "att", 8 }, { "rel", 220 }, { "sc", 1 } } }, { "Bus - Glue", { { "thr", -16 }, { "ratio", 2 }, { "att", 30 }, { "rel", 140 }, { "knee", 12 }, { "make", 2 }, { "kt", 1 }, { "kf", 90 } } } };
}
class G1 : public SpiceProcessor
{
public:
    G1() : SpiceProcessor ("Crown G1", params(), presets(), capBits ({ vyno::sRatio, vyno::sLevel }), true) {}
#define R(x) std::atomic<float>* x = raw (#x);
    R (thr) R (ratio) R (knee) R (att) R (rel) R (pdr) R (make) R (ref) R (det) R (kt) R (kf) R (sc) R (mix) R (out)
#undef R
    std::atomic<float> gr { 0 }, in { -90 };
    float peakRef() const { return *ref > .5f && *ratio > 1 ? -compCurve (0, *thr, *ratio, *knee) : 0.0f; }
    void prepare (double, int) override { key.reset(); lastT = -1; lev = ms = avg = g = 0; mk = db2lin (jmin (36.0f, *make + *out + peakRef())); mx = *mix * .01f; }
    void render (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* side) override
    {
        const int n = io.getNumSamples(), nc = io.getNumChannels(), t = (int) *kt; const bool ext = *sc > .5f && side != nullptr; const float f = *kf; if (t != lastT || f != lastF) { lastT = t; lastF = f; if (t > 0) key.set (t == 1 ? SvfCoef::HighPass : t == 2 ? SvfCoef::LowPass : SvfCoef::BandPass, f, t == 3 ? 1.2 : .7071, 0, rate); }
        const float th = *thr, ra = *ratio, kn = *knee, up = coefMs (.05, rate), dn = coefMs (6, rate), rc = coefMs (10, rate), ca = coefMs (*att, rate), pd = *pdr * .01f, cr = coefMs (*rel, rate), cf = coefMs (*rel * (1 - .85f * pd), rate), av = coefMs (*rel * 3, rate), sm = 1 - coefMs (20, rate), tm = db2lin (jmin (36.0f, *make + *out + peakRef())), to = db2lin (*out), tx = *mix * .01f; const bool rms = *det > .5f; float worst = 0, pk = 0; od += (to - od);
        for (int i = 0; i < n; ++i)
        {
            float k = 0, p2 = 0; const int kc = ext ? side->getNumChannels() : nc; for (int c = 0; c < jmin (2, kc); ++c) { float s = ext ? side->getSample (c, i) : io.getSample (c, i); if (t > 0) s = key.tick (c, s); k = jmax (k, std::abs (s)); p2 = jmax (p2, s * s); } pk = jmax (pk, k); ms = p2 + (ms - p2) * rc; lev = k > lev ? k + (lev - k) * up : k + (lev - k) * dn; const float d = rms ? .5f * lin2db (ms * 2) : lin2db (lev), want = compCurve (d, th, ra, kn);
            const float a = std::abs (want), e = std::abs (g); if (want * g < 0) g = 0; if (a > e) g = want + (g - want) * ca; else { const float r = e > std::abs (avg) * 1.2f ? cf : cr; g = want + (g - want) * r; } avg = g + (avg - g) * av; if (std::abs (g) > std::abs (worst)) worst = g;
            mk += (tm - mk) * sm; mx += (tx - mx) * sm; const float q = db2lin (jlimit (-60.0f, 12.0f, g)) * mk, z = od * (1 - mx) + q * mx; for (int c = 0; c < nc; ++c) io.getWritePointer (c)[i] *= z;
        }
        gr = worst; in = lin2db (pk);
    }
    float trackLoud() const { return ear.ready() ? ear.level (.8f) + ear.crest() * .55f : -12.0f; }
    float linkGet (int k) const override { return k == vyno::sRatio ? (get ("thr") > -1 ? 1.0f : jlimit (1.0f, 10.0f, get ("ratio"))) : k == vyno::sLevel ? get ("out") : vyno::neutral()[(size_t) k]; }
    void linkWrite (uint32_t m, const vyno::Settings& v) override { if (has (m, vyno::sRatio)) { const float r = v[vyno::sRatio]; if (r < 1.05f) { set ("thr", 0); set ("ratio", 1); } else { const bool fresh = get ("thr") > -1; const float w = jlimit (1.5f, 7.0f, r * 1.5f); set ("thr", jlimit (-50.0f, -3.0f, trackLoud() - w / (1 - 1 / r))); set ("ratio", r); if (fresh) set ("make", get ("make") + w * .6f); } } if (has (m, vyno::sLevel)) set ("out", v[vyno::sLevel]); }
    String vyno (int take, juce::Random& q) override
    {
        static const struct { const char* n; float gr, r, at, rl, pd, kn; } S[] { { "Control", 5, 4, 6, 90, 40, 6 }, { "Fast catch", 6, 8, .8f, 50, 30, 3 }, { "Punch", 4.5f, 4, 28, 70, 60, 4 }, { "Glue", 2.5f, 2, 30, 150, 50, 12 }, { "Dense", 8, 5, 3, 60, 50, 6 } }; const auto& s = S[take % 5]; const bool vox = ear.looksLikeVocal(); const auto c = chain(); auto j = [&] (float a) { return 1 + (q.nextFloat() * 2 - 1) * a; }; float w = s.gr * j (.08f); String why; if (c.ratio > 1.3f) { w *= .6f; why = " " + c.comps[0] + " already compresses this track, so I do less."; }
        const float th = jlimit (-50.0f, -3.0f, trackLoud() - w / (1 - 1 / s.r)), mk2 = w * .7f, kf2 = vox ? 120.0f : 90.0f; set ("thr", th); set ("ratio", s.r); set ("att", s.at * j (.12f)); set ("rel", s.rl * j (.12f)); set ("pdr", s.pd); set ("knee", s.kn); set ("make", mk2); set ("ref", 0); set ("det", 0); set ("kt", 1); set ("kf", kf2); set ("sc", 0); set ("mix", 100); set ("out", 0);
        return String (s.n) + (vox ? " vocal" : " mix") + " setting: starts at " + String (th, 1) + " dB, " + String ((int) s.r) + ":1, about " + String (w, 1) + " dB off the peaks and " + String (mk2, 1) + " dB back. It ignores rumble below " + String ((int) kf2) + " Hz." + why;
    }
    juce::AudioProcessorEditor* createEditor() override;
private:
    Svf2 key; int lastT = -1; float lastF = 0, lev = 0, ms = 0, avg = 0, g = 0, mk = 1, mx = 1, od = 1;
};
class Ed : public SpiceEditor
{
public:
    Ed (G1& q) : SpiceEditor (q, 1180, 620, 71), p (q)
    {
        nameW = 190; header(); auto& s = pad ({ 300, 80, 400, 330 }, [this] (Graphics& g, RF r, bool) { graph (g, r); }, {}, "Drag left and right for threshold, up and down for ratio"); s.setMouseCursor (juce::MouseCursor::DraggingHandCursor); live.push_back (&s); s.down = [this] (const juce::MouseEvent& e) { sp.undo.beginNewTransaction(); move (e); }; s.drag = [this] (const juce::MouseEvent& e) { move (e); }; auto& m = pad ({ 716, 80, 92, 330 }, [this] (Graphics& g, RF r, bool) { bar (g, r); }, {}, "Red: turning down. White: turning up"); live.push_back (&m);
        dial ("thr", { 832, 82, 96, 118 }, "Threshold", " dB", false, true); dial ("ratio", { 942, 82, 96, 118 }, "Ratio", ":1", false, true); dial ("make", { 1052, 82, 96, 118 }, "Makeup", " dB", false, true); dial ("att", { 832, 216, 96, 118 }, "Attack", " ms", false, true); dial ("rel", { 942, 216, 96, 118 }, "Release", " ms", false, true); dial ("out", { 1052, 216, 96, 118 }, "Output", " dB", false, true);
        auto st = [] (Graphics& g, RF r, const String& t, bool on, bool h) { sp::button (g, r, t, on, h, 15); }; segment ("ref", 0, { 830, 364, 76, 34 }, "Low ref", st).setTooltip ("Quiet parts keep their level"); segment ("ref", 1, { 908, 364, 76, 34 }, "Peak ref", st).setTooltip ("Peaks keep their level, quiet parts come up"); segment ("det", 0, { 998, 364, 72, 34 }, "Peak", st); segment ("det", 1, { 1072, 364, 72, 34 }, "RMS", st);
        dial ("knee", { 312, 462, 84, 106 }, "Knee", " dB", false); dial ("pdr", { 424, 462, 84, 106 }, "Auto release", "%", false).setTooltip ("Lets go faster after short peaks"); dial ("mix", { 536, 462, 84, 106 }, "Mix", "%", false); const char* kn[] { "Off", "High pass", "Low pass", "Bell" }; for (int i = 0; i < 4; ++i) segment ("kt", i, { 666 + 82.0f * (float) i, 494, 78, 36 }, kn[i], st); dial ("kf", { 1008, 462, 84, 106 }, "Key", " Hz", false); segment ("sc", 1, { 1100, 494, 50, 36 }, "Ext", st).click = [this] { sp.undo.beginNewTransaction(); sp.set ("sc", sp.get ("sc") > .5f ? 0.0f : 1.0f); }; open();
    }
    static constexpr float X0 = 44, Y0 = 16, S = 288; float x (float d) const { return X0 + (d + 60) / 60 * (S + 48); } float y (float d) const { return Y0 + S - (d + 60) / 66 * S; }
    void move (const juce::MouseEvent& e) { const float t = jlimit (-60.0f, 0.0f, (e.position.x - X0) / (S + 48) * 60 - 60); sp.set ("thr", t); const float o = jlimit (-60.0f, 6.0f, 60 - 60 - (e.position.y - Y0) / S * 66 + 6), over = 0 - t; if (over > 3 && e.mouseWasDraggedSinceMouseDown()) { const float sl = jlimit (.02f, 2.0f, (o - t) / over + 1); sp.set ("ratio", jlimit (.5f, 50.0f, 1 / jmax (.02f, sl))); } }
    void graph (Graphics& g, RF r)
    {
        sp::screen (g, r, 12); for (int d = -60; d <= 0; d += 12) { g.setColour (juce::Colours::white.withAlpha (.09f)); g.drawLine (x ((float) d), Y0, x ((float) d), Y0 + S, 1); g.drawLine (X0, y ((float) d), X0 + S + 48, y ((float) d), 1); text (g, String (d), { 4, y ((float) d) - 9, 34, 18 }, sans (13), sp::ash, Justification::centredRight); text (g, String (d), { x ((float) d) - 18, Y0 + S + 3, 36, 18 }, sans (13), sp::ash); }
        g.setColour (juce::Colours::white.withAlpha (.18f)); g.drawLine (x (-60), y (-60), x (0), y (0), 1.2f); const float th = p.thr->load(), ra = p.ratio->load(), kn = p.knee->load(); auto f = [&] (float d) { return d + compCurve (d, th, ra, kn) + p.make->load() + p.peakRef(); }; { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (juce::Rectangle<float> (X0, Y0, S + 48, S).toNearestInt()); Path c; c.startNewSubPath (x (-60), y (f (-60))); for (float d = -59; d <= 0; d += 1) c.lineTo (x (d), y (f (d))); neon (g, c, sp::pink, 2.6f); const float lv = jlimit (-60.0f, 0.0f, p.in.load()); g.setColour (juce::Colours::white); g.fillEllipse (x (lv) - 5, y (f (lv)) - 5, 10, 10); } g.setColour (sp::blush); g.drawEllipse (x (th) - 8, jlimit (Y0, Y0 + S, y (f (th))) - 8, 16, 16, 2.2f);
    }
    void bar (Graphics& g, RF r) { sp::screen (g, r); const float v = jlimit (-24.0f, 12.0f, p.gr.load()); shown = std::abs (v) > std::abs (shown) ? v : shown + (v - shown) * .25f; const float z = r.getY() + 20 + 250 * 12 / 36.0f, k = 250 / 36.0f; for (int d = 12; d >= -24; d -= 6) text (g, String (d), { r.getX() + 4, z - (float) d * k - 9, 30, 18 }, sans (13), sp::ash, Justification::centredRight); RF b (r.getX() + 44, r.getY() + 20, 28, 250); g.setColour (Colour (0xff060607)); g.fillRoundedRectangle (b, 4); g.setColour (shown < 0 ? sp::pink : sp::salt); g.fillRoundedRectangle (b.getX() + 3, shown < 0 ? z : z - shown * k, 22, jmax (1.5f, std::abs (shown) * k), 2); text (g, String (shown, 1), { r.getX(), r.getBottom() - 44, r.getWidth(), 30 }, round_ (21), juce::Colours::white); }
    void skin (Graphics& g) override { sp::panel (g, { 284, 64, 880, 362 }, false, 72); sp::panel (g, { 284, 438, 880, 146 }, false, 73); { juce::Graphics::ScopedSaveState ss (g); Path c; c.addRoundedRectangle (286, 440, 876, 142, 11); g.reduceClipRegion (c); crown::splat (g, 1150, 590, 210, 70, 15, .6f); crown::splat (g, 290, 590, 120, 50, 16, .5f); } int z = 0; const bool photo = BinaryData::getNamedResource ("playerB_jpg", z) != nullptr; crown::picture (g, { 16, 64, 256, photo ? 318.0f : 520.0f }, "playerB_jpg"); if (photo) { sp::panel (g, { 16, 384, 256, 200 }, false, 74); juce::Graphics::ScopedSaveState ss (g); Path c; c.addRoundedRectangle (18, 386, 252, 196, 11); g.reduceClipRegion (c); crown::splat (g, 120, 560, 170, 70, 21, .7f); crown::mark (g, { 84, 402, 120, 84 }, 8); text (g, "G1", { 16, 488, 256, 84 }, script (58), juce::Colours::white); } g.setColour (crown::red.withAlpha (.8f)); g.drawRoundedRectangle (16, 64, 256, 520, 11, 1.6f); text (g, "What it listens to", { 666, 466, 324, 22 }, sans (15), sp::salt); }
    G1& p; float shown = 0;
};
juce::AudioProcessorEditor* G1::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new G1(); }
