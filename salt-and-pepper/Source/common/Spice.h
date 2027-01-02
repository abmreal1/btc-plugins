#pragma once
// The S&P Audio (Salt & Pepper) family: shared linking, processing helpers and look.
#include "Ui.h"

namespace shx
{
//==============================================================================
/** Oversampler that copes with any block size and has a whole-sample latency. */
struct Over
{
    std::unique_ptr<juce::dsp::Oversampling<float>> os; int block = 0, factor = 1;
    void prepare (int stages, int maxBlock)
    {
        block = jmax (32, maxBlock); factor = 1 << stages;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, stages, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true); os->initProcessing ((size_t) block); os->reset();
    }
    int latency() const { return juce::roundToInt (os->getLatencyInSamples()); }
    /** fn (channel, sample index at the base rate, sample) -> sample, run at the high rate. Channels are handled one after the other. */
    template <typename F> void process (float* const* ch, int nc, int n, F&& fn)
    {
        for (int at = 0; at < n; at += block)
        {
            const int m = jmin (block, n - at); float* p[2] { ch[0] + at, nc > 1 ? ch[1] + at : ch[0] + at };
            juce::dsp::AudioBlock<float> b (p, (size_t) nc, (size_t) m); auto up = os->processSamplesUp (b);
            for (int c = 0; c < nc; ++c) { auto* x = up.getChannelPointer ((size_t) c); for (int i = 0; i < m * factor; ++i) x[i] = fn (c, at + i / factor, x[i]); }
            os->processSamplesDown (b);
        }
    }
};

//==============================================================================
/** Suite plugin that also looks at which other BTC plugins share its track, so Vyno.ai doesn't do the same job twice. */
class SpiceProcessor : public SuiteProcessor
{
public:
    SpiceProcessor (const char* n, std::vector<PDef> d, std::vector<Preset> p, uint32_t caps_, bool sidechain = false) : SuiteProcessor (n, std::move (d), std::move (p), sidechain), caps (caps_) {}
    uint32_t linkCaps() const override { return caps; }
    void linkSet (uint32_t mask, const vyno::Settings& v) override { undo.beginNewTransaction ("Vyno Mix Assistant"); linkWrite (mask, v); presetName = "Mix Assistant"; }
    virtual void linkWrite (uint32_t mask, const vyno::Settings&) = 0;
    static bool has (uint32_t m, int k) { return (m >> k & 1) != 0; }

    struct Chain { float ratio = 1, sat = 0; juce::StringArray names, comps, sats; };
    /** Other linked plugins on the same track. Needs the DAW to pass on track names. */
    Chain chain() const
    {
        Chain c; const auto track = linkClient.trackName(); auto* sh = link->get(); if (track.isEmpty() || sh == nullptr) return c;
        for (auto& s : sh->slots)
        {
            if (s.owner == 0 || vyno::nowMs() - s.beat > 6000 || s.named == 0 || vyno::Link::read (s.name) != track) continue;
            const auto p = vyno::Link::read (s.plugin); if (p.isEmpty() || p == title) continue;
            c.names.addIfNotAlreadyThere (p); const uint32_t m = s.caps; const float r = s.now[vyno::sRatio], q = s.now[vyno::sSat];
            if (has (m, vyno::sRatio) && r > 1.3f) { c.ratio = jmax (c.ratio, r); c.comps.addIfNotAlreadyThere (p); }
            if (has (m, vyno::sSat) && q > 5) { c.sat = jmax (c.sat, q); c.sats.addIfNotAlreadyThere (p); }
        }
        return c;
    }
private:
    const uint32_t caps; juce::SharedResourcePointer<vyno::Link> link;
};
inline uint32_t capBits (std::initializer_list<int> l) { uint32_t m = 0; for (int i : l) m |= 1u << i; return m; }

//==============================================================================
namespace sp
{
    #if SP_CROWN   // the red Vyno.ai compressors
    const Colour pink (0xffff2b2f), blush (0xffff8f88);
   #else
    const Colour pink (0xffff5fa8), blush (0xffffa9d0);
   #endif
    const Colour coal (0xff121214), iron (0xff232327), salt (0xfff4f3f0), steel (0xffb9babd), ash (0xff8d8e93);

    inline void metal (Graphics& g, RF r, float rad, Colour a, Colour b, int seed, float grain = .05f)
    {
        juce::Graphics::ScopedSaveState ss (g); Path p; p.addRoundedRectangle (r, rad); g.reduceClipRegion (p);
        juce::ColourGradient gr (a, r.getX(), r.getY(), b, r.getRight(), r.getBottom(), false); gr.addColour (.35, a.brighter (.10f)); gr.addColour (.6, b.interpolatedWith (a, .35f)); g.setGradientFill (gr); g.fillRect (r);
        juce::Random q (seed); for (float y = r.getY(); y < r.getBottom(); y += 1) { const float v = q.nextFloat(); g.setColour ((v > .5f ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (v - .5f) * 2 * grain)); const float x = r.getX() - 40 + q.nextFloat() * r.getWidth() * .4f; g.fillRect (x, y, r.getWidth() * (.5f + q.nextFloat()), 1.0f); }
    }
    inline void panel (Graphics& g, RF r, bool light, int seed)
    {
        g.setColour (juce::Colours::black.withAlpha (.45f)); g.fillRoundedRectangle (r.translated (0, 4), 12);
        if (light) metal (g, r, 12, Colour (0xffc6c7ca), Colour (0xff8b8c91), seed, .09f); else metal (g, r, 12, Colour (0xff2b2b2f), Colour (0xff17171a), seed);
        g.setColour (juce::Colours::white.withAlpha (light ? .6f : .13f)); g.drawRoundedRectangle (r.reduced (1.2f), 11, 1.4f); g.setColour (juce::Colours::black.withAlpha (.8f)); g.drawRoundedRectangle (r, 12, 1.2f);
    }
    inline void screen (Graphics& g, RF r, float rad = 10)
    {
        g.setColour (juce::Colours::white.withAlpha (.16f)); g.drawRoundedRectangle (r.expanded (1.5f).translated (0, 1), rad + 1, 1.5f); g.setGradientFill ({ Colour (0xff0b0b0d), 0, r.getY(), Colour (0xff1b1a1e), 0, r.getBottom(), false }); g.fillRoundedRectangle (r, rad); g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, rad, 2);
    }
    /** A drift of grains heaped in a corner. dir: -1 left, +1 right. */
    inline void drift (Graphics& g, float x, float y, float w, float h, bool pepper, int dir, int seed)
    {
        juce::Random q (seed); const int n = (int) (w * h * .055f);
        for (int i = 0; i < n; ++i)
        {
            const float u = std::pow (q.nextFloat(), 1.5f), top = h * std::pow (1 - u, 1.7f), v = q.nextFloat(), stray = q.nextInt (14) == 0 ? q.nextFloat() * h * .5f : 0, px = dir < 0 ? x + u * w : x - u * w, py = y - v * top - stray, s = (pepper ? 1.3f : 1.5f) + q.nextFloat() * (pepper ? 2.0f : 2.5f);
            Path c; const int k = 4 + q.nextInt (2); const float a0 = q.nextFloat() * 6.28f; for (int j = 0; j < k; ++j) { const float a = a0 + 6.2832f * (float) j / (float) k, rr = s * (.75f + .35f * q.nextFloat()); if (j == 0) c.startNewSubPath (px + std::cos (a) * rr, py + std::sin (a) * rr); else c.lineTo (px + std::cos (a) * rr, py + std::sin (a) * rr); } c.closeSubPath();
            if (pepper) { const float t = q.nextFloat(); g.setColour (Colour (0xff17120f).interpolatedWith (t > .75f ? Colour (0xffc2a684) : Colour (0xff6a513c), q.nextFloat())); g.fillPath (c); }
            else { const float t = .74f + .26f * q.nextFloat(); g.setColour (Colour::fromFloatRGBA (t, t, t * .995f, .94f)); g.fillPath (c); g.setColour (juce::Colours::black.withAlpha (.22f)); g.strokePath (c, juce::PathStrokeType (.5f)); }
        }
    }
    /** One of the two glass shakers. fill is how full it is, wave lifts the arms. */
    inline void shaker (Graphics& g, RF r, bool pepper, float fill = .8f, float wave = 1, float tilt = 0)
    {
        juce::Graphics::ScopedSaveState ss (g); const float w = r.getWidth(), h = r.getHeight(), cx = r.getCentreX(), x0 = cx - w * .30f, y0 = r.getY() + h * .27f, bw = w * .60f, bh = h * .71f; g.addTransform (juce::AffineTransform::rotation (tilt, cx, r.getCentreY()));
        const float lw = jmax (1.4f, w * .035f);
        for (int s : { -1, 1 }) { Path a; const float ax = cx + (float) s * bw * .50f, ay = y0 + bh * .50f, hx = cx + (float) s * w * .50f, hy = ay - h * (.20f * wave - .04f); a.startNewSubPath (ax, ay); a.quadraticTo (ax + (float) s * w * .13f, ay + h * .03f, hx, hy); g.setColour (Colour (0xff08080a)); g.strokePath (a, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); for (int f = -1; f < 2; ++f) { const float an = (float) s * .35f + (float) f * .6f; g.drawLine (hx, hy, hx + std::sin (an) * w * .07f, hy - std::cos (an) * w * .07f, lw * .9f); } g.setColour (juce::Colours::white.withAlpha (.25f)); g.strokePath (a, juce::PathStrokeType (lw * .25f)); }
        auto body = [&] (float in) { Path b; const float t = bw * .10f; b.startNewSubPath (x0 + t + in, y0 + in); b.lineTo (x0 + bw - t - in, y0 + in); b.lineTo (x0 + bw - in, y0 + bh - bw * .12f - in); b.quadraticTo (x0 + bw - in, y0 + bh - in, x0 + bw - bw * .14f - in, y0 + bh - in); b.lineTo (x0 + bw * .14f + in, y0 + bh - in); b.quadraticTo (x0 + in, y0 + bh - in, x0 + in, y0 + bh - bw * .12f - in); b.closeSubPath(); return b; };
        auto glass = body (0), inner = body (w * .035f); g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillEllipse (x0 - w * .03f, y0 + bh - h * .025f, bw * 1.1f, h * .05f);
        g.setGradientFill ({ Colour (0xb8dfe4ea), x0, 0, Colour (0x908f949c), x0 + bw, 0, false }); g.fillPath (glass);
        { juce::Graphics::ScopedSaveState s2 (g); g.reduceClipRegion (inner); const float top = y0 + bh * (1 - .94f * jlimit (0.0f, 1.0f, fill)); RF c (x0, top, bw, y0 + bh - top); g.setGradientFill (pepper ? juce::ColourGradient (Colour (0xff3a2f29), x0, 0, Colour (0xff171210), x0 + bw, 0, false) : juce::ColourGradient (Colour (0xfff8f7f4), x0, 0, Colour (0xffc9c8c6), x0 + bw, 0, false)); g.fillRect (c);
          juce::Random q (pepper ? 41 : 17); const int n = (int) (bw * bh * .09f); for (int i = 0; i < n; ++i) { const float px = x0 + q.nextFloat() * bw, py = y0 + q.nextFloat() * bh, d = jmax (.9f, w * .018f) * (.6f + q.nextFloat()); const float t = q.nextFloat(); if (py < top) continue; g.setColour (pepper ? (t > .7f ? Colour (0xffb79b7c) : t > .35f ? Colour (0xff6d5543) : Colour (0xff0d0a09)) : (t > .5f ? juce::Colours::white : Colour (0xffa9a9a9))); g.fillRect (px, py, d, d); } }
        g.setGradientFill ({ juce::Colours::white.withAlpha (.75f), x0 + bw * .1f, 0, juce::Colours::transparentWhite, x0 + bw * .3f, 0, false }); g.fillRoundedRectangle (x0 + bw * .12f, y0 + bh * .06f, bw * .10f, bh * .84f, bw * .05f); g.setColour (juce::Colours::white.withAlpha (.6f)); g.strokePath (glass, juce::PathStrokeType (jmax (1.0f, w * .014f))); g.setColour (juce::Colours::black.withAlpha (.5f)); g.strokePath (glass, juce::PathStrokeType (jmax (.6f, w * .006f)));
        // cap
        RF neck (x0 + bw * .06f, y0 - h * .055f, bw * .88f, h * .07f), lid (x0 + bw * .02f, y0 - h * .125f, bw * .96f, h * .085f); juce::ColourGradient cg (Colour (0xff6f7074), x0, 0, Colour (0xff55565a), x0 + bw, 0, false); cg.addColour (.25, Colour (0xfff2f2f3)); cg.addColour (.5, Colour (0xffa4a5a9)); cg.addColour (.75, Colour (0xffd9dadc));
        Path dome; dome.startNewSubPath (lid.getX() + lid.getWidth() * .04f, lid.getY() + 1); dome.cubicTo (lid.getX() + lid.getWidth() * .1f, y0 - h * .27f, lid.getRight() - lid.getWidth() * .1f, y0 - h * .27f, lid.getRight() - lid.getWidth() * .04f, lid.getY() + 1); dome.closeSubPath(); g.setGradientFill (cg); g.fillPath (dome); g.fillRoundedRectangle (neck, 2); g.fillRoundedRectangle (lid, h * .02f); g.setColour (juce::Colours::black.withAlpha (.55f)); g.drawRoundedRectangle (lid, h * .02f, jmax (.7f, w * .008f)); g.strokePath (dome, juce::PathStrokeType (jmax (.7f, w * .008f)));
        for (int i = -2; i <= 2; ++i) { const float ex = cx + (float) i * bw * .14f, ey = y0 - h * (.195f - .008f * (float) (i * i)); g.setColour (Colour (0xff1a1a1c)); g.fillEllipse (ex - w * .018f, ey - w * .012f, w * .036f, w * .024f); }
        // face
        const float fy = y0 + bh * .38f, e = w * .052f; for (int s : { -1, 1 }) { const float ex = cx + (float) s * bw * .17f; g.setColour (pepper ? salt : Colour (0xff0c0c0e)); g.fillEllipse (ex - e, fy - e * 1.35f, e * 2, e * 2.7f); g.setColour (pepper ? Colour (0xff0c0c0e) : juce::Colours::white); g.fillEllipse (ex - e * .45f + (pepper ? 0 : e * .2f), fy - e * (pepper ? .5f : .9f), e * (pepper ? 1.1f : .7f), e * (pepper ? 1.3f : .7f)); }
        Path m; const float my = fy + bh * .12f, mw = bw * .24f; m.startNewSubPath (cx - mw, my); m.quadraticTo (cx, my + bh * .05f, cx + mw, my); m.quadraticTo (cx + mw * .7f, my + bh * .17f, cx, my + bh * .17f); m.quadraticTo (cx - mw * .7f, my + bh * .17f, cx - mw, my); g.setColour (pink); g.fillPath (m); g.setColour (Colour (0xff3a0a22)); g.strokePath (m, juce::PathStrokeType (jmax (.8f, w * .012f)));
    }
    inline void led (Graphics& g, float cx, float cy, float r, bool on) { if (on) { g.setGradientFill ({ pink.withAlpha (.75f), cx, cy, pink.withAlpha (0.0f), cx + r * 2.8f, cy, true }); g.fillEllipse (cx - r * 2.8f, cy - r * 2.8f, r * 5.6f, r * 5.6f); } g.setColour (Colour (0xff060607)); g.fillEllipse (cx - r - 1.5f, cy - r - 1.5f, r * 2 + 3, r * 2 + 3); g.setGradientFill ({ on ? Colour (0xffffd6e9) : Colour (0xff55565b), cx - r * .3f, cy - r * .4f, on ? pink : Colour (0xff232327), cx + r * .8f, cy + r, true }); g.fillEllipse (cx - r, cy - r, r * 2, r * 2); }
    inline void button (Graphics& g, RF r, const String& s, bool on, bool hot, float fs = 17)
    {
        r = r.reduced (1.5f); g.setGradientFill (on ? juce::ColourGradient (pink.brighter (.35f), 0, r.getY(), pink.darker (.15f), 0, r.getBottom(), false) : juce::ColourGradient (Colour (0xff3a3a3f), 0, r.getY(), Colour (0xff1c1c1f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 7); g.setColour (hot ? blush : on ? blush.withAlpha (.8f) : Colour (0xff6b6c72)); g.drawRoundedRectangle (r, 7, 1.4f); text (g, s, r.reduced (5, 0), sans (fs), on ? Colour (0xff250513) : salt);
    }
}

//==============================================================================
/** Knob with a knurled black skirt, steel cap and a pink light ring; value under it. */
class SpiceKnob : public Knob
{
public:
    SpiceKnob (SuiteProcessor& p, const String& id, bool lightPanel) : Knob (p, id, Look::SkinKnob), light (lightPanel) {}
    bool light, big = false;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat(); const float d = jmin (b.getWidth(), b.getHeight()), r = d / 2 - 2, cx = b.getCentreX(), cy = b.getY() + d / 2; const bool hot = isMouseOverOrDragging(); const float a0 = juce::degreesToRadians (-135.0f), a1 = -a0, ang = a0 + (a1 - a0) * prop(), z = getMinimum() < 0 && getMaximum() > 0 ? a0 + (a1 - a0) * (float) valueToProportionOfLength (0) : a0;
        g.setColour (juce::Colours::black.withAlpha (.45f)); g.fillEllipse (cx - r * .84f, cy - r * .80f, r * 1.68f, r * 1.72f); g.setColour (Colour (0xff0a0a0c)); g.fillEllipse (cx - r, cy - r, r * 2, r * 2); const float w = jmax (3.0f, r * .10f), rr = r - w;
        g.setColour (Colour (0xff36363b)); g.strokePath (arc (cx, cy, rr, a0, a1), juce::PathStrokeType (w * .8f)); if (std::abs (ang - z) > .012f) neon (g, arc (cx, cy, rr, jmin (z, ang), jmax (z, ang)), hot ? sp::blush : sp::pink, w * .62f);
        const float k = r * .76f; g.setGradientFill ({ Colour (0xff4b4b50), cx - k, cy - k, Colour (0xff0e0e10), cx + k * .5f, cy + k, false }); g.fillEllipse (cx - k, cy - k, k * 2, k * 2); const int nk = big ? 72 : 36; for (int i = 0; i < nk; ++i) { const float a = 6.28319f * (float) i / (float) nk + ang; g.setColour (juce::Colours::black.withAlpha (.5f)); g.drawLine (cx + std::sin (a) * k * .88f, cy - std::cos (a) * k * .88f, cx + std::sin (a) * k, cy - std::cos (a) * k, big ? 2.0f : 1.3f); }
        const float c = k * .80f; for (int i = 0; i < 60; ++i) { const float a = (float) i * .10472f, v = .5f + .5f * std::cos (a * 2 - .9f), v2 = .5f + .5f * std::cos (a * 6 + .6f); Path s; s.addPieSegment (cx - c, cy - c, c * 2, c * 2, a, a + .115f, 0); g.setColour (Colour (0xff77787d).interpolatedWith (Colour (0xfff5f5f6), v * v * .85f + v2 * .12f)); g.fillPath (s); }
        g.setColour (juce::Colours::black.withAlpha (.7f)); g.drawEllipse (cx - c, cy - c, c * 2, c * 2, 1.3f); g.setColour (Colour (0xff101012)); g.drawLine (cx + std::sin (ang) * c * .45f, cy - std::cos (ang) * c * .45f, cx + std::sin (ang) * c * .93f, cy - std::cos (ang) * c * .93f, jmax (2.6f, r * .075f));
        if (b.getHeight() > d + 12) { RF t (b.getX(), b.getY() + d, b.getWidth(), b.getHeight() - d); text (g, hot ? shown() + suffix : caption, t, sans (jmin (17.0f, t.getHeight() * .74f)), light ? (hot ? sp::pink.darker (.6f) : Colour (0xff18181a)) : hot ? sp::blush : sp::salt); }
    }
};

class SpiceEditor : public SuiteEditor
{
public:
    SpiceEditor (SpiceProcessor& p, int w, int h, int pepperSeed) : SuiteEditor (p, w, h, .9f), spp (p), seed (pepperSeed) {}
    SpiceKnob& dial (const String& id, RF r, String cap, String suffix, bool lightPanel, bool big = false) { auto k = std::make_unique<SpiceKnob> (sp, id, lightPanel); auto& ref = *k; ref.caption = cap; ref.suffix = suffix; ref.big = big; ref.useLook(); canvas.addAndMakeVisible (ref); ref.setBounds (r.toNearestInt()); dials.push_back (std::move (k)); return ref; }
    static constexpr float top = 52, foot = 34;
    void header()
    {
        const float w = (float) W; auto st = [] (Graphics& g, RF r, const String& s, bool h) { sp::button (g, r, s, false, h, 16); }; float x = w - 10 - 118; pad ({ x, 8, 118, 36 }, [] (Graphics& g, RF r, bool h) { vynoButton (g, r, h); }, [this] { vynoClick(); }, "Listen to the track and set this plugin up. Click again for a different take.");
        auto add = [&] (float bw, String s, std::function<void()> c, String tip) -> Pad& { x -= bw + 4; auto& q = pad ({ x, 10, bw, 32 }, [=] (Graphics& g, RF r, bool h) { st (g, r, s, h); }, std::move (c), tip); return q; };
        add (54, "Save", [this] { savePrompt(); }, "Save as my preset"); auto& ab = add (34, "", [this] { sp.toggleAB(); }, "Switch between setup A and B"); ab.draw = [this] (Graphics& g, RF r, bool h) { sp::button (g, r, sp.slotB ? "B" : "A", true, h, 16); }; live.push_back (&ab); add (50, "A > B", [this] { sp.copyAB(); toast.show ("Copied this setup to the other slot."); }, "Copy this setup to the other slot");
        auto icon = [&] (float dir, std::function<void()> c, String tip) { x -= 36; pad ({ x, 10, 32, 32 }, [=] (Graphics& g, RF r, bool h) { sp::button (g, r, "", false, h); arrow (g, r.reduced (8, 9), dir, sp::salt); }, std::move (c), tip); }; icon (1, [this] { sp.undo.redo(); }, "Redo"); icon (-1, [this] { sp.undo.undo(); }, "Undo");
        const float left = nameW + 20, right = x - 8; auto& pm = pad ({ left + 32, 10, right - left - 64, 32 }, [this] (Graphics& g, RF r, bool h) { r = r.reduced (1.5f); g.setColour (Colour (0xff060607)); g.fillRoundedRectangle (r, 6); g.setColour (h ? sp::blush : Colour (0xff6b6c72)); g.drawRoundedRectangle (r, 6, 1.3f); text (g, sp.presetName, r.reduced (6, 0), sans (16), sp::salt); }, {}, "Presets"); pm.click = [this, &pm] { presetMenu (&pm); }; live.push_back (&pm);
        pad ({ left, 10, 30, 32 }, [] (Graphics& g, RF r, bool h) { sp::button (g, r, "", false, h); tri (g, r.reduced (10, 9), true, sp::salt); }, [this] { sp.step (-1); }, "Previous preset"); pad ({ right - 30, 10, 30, 32 }, [] (Graphics& g, RF r, bool h) { sp::button (g, r, "", false, h); tri (g, r.reduced (10, 9), false, sp::salt); }, [this] { sp.step (1); }, "Next preset");
        auto& f = pad ({ 120, (float) H - foot + 2, w - 130, foot - 4 }, [this] (Graphics& g, RF r, bool) { footer (g, r); }, {}, "Meters, and the other BTC plugins on this track"); f.setMouseCursor (juce::MouseCursor::NormalCursor); live.push_back (&f);
    }
    void paintSkin (Graphics& g) override
    {
        const float w = (float) W, h = (float) H; sp::metal (g, { 0, 0, w, h }, 0, Colour (0xff1e1e21), Colour (0xff0d0d0f), seed, .045f); g.setGradientFill ({ Colour (0xff34343a), 0, 0, Colour (0xff151517), 0, top, false }); g.fillRect (0.0f, 0.0f, w, top); g.setColour (sp::pink); g.fillRect (0.0f, top - 2, w, 2.0f);
       #if SP_CROWN
        { Path v; v.startNewSubPath (14, 15); v.lineTo (25, 38); v.lineTo (36, 15); g.setColour (sp::pink); g.strokePath (v, juce::PathStrokeType (5)); }
        text (g, sp.title, { 48, 0, nameW - 36, top - 2 }, round_ (24), sp::salt, Justification::centredLeft);
       #else
        text (g, "S&P", { 12, -2, 64, top }, script (25), sp::salt, Justification::centredLeft); text (g, sp.title, { 72, 0, nameW - 60, top - 2 }, round_ (24), sp::salt, Justification::centredLeft);
       #endif
        skin (g); text (g, "BTC Studios", { 14, h - foot, 110, foot }, sans (14), sp::ash, Justification::centredLeft);
    }
    virtual void skin (Graphics&) = 0;
    void footer (Graphics& g, RF r)
    {
        if (--wait < 0) { wait = 30; others = spp.chain().names; linked = sp.linkClient.linked(); }
        sp::led (g, r.getX() + 10, r.getCentreY(), 4.5f, linked); const String s = ! linked ? "Vyno link off" : others.isEmpty() ? "Linked to Vyno" : "Linked. Also on this track: " + others.joinIntoString (", "); text (g, s, { r.getX() + 24, r.getY(), r.getWidth() - 300, r.getHeight() }, sans (14), sp::steel, Justification::centredLeft);
        for (int k = 0; k < 2; ++k) { auto& m = k ? out : in; m.feed (jmax (SuiteProcessor::take (k ? sp.outPeak : sp.inPeak, 0), SuiteProcessor::take (k ? sp.outPeak : sp.inPeak, 1))); const float x = r.getRight() - 262 + (float) k * 134; text (g, k ? "OUT" : "IN", { x, r.getY(), 30, r.getHeight() }, sans (13), sp::ash, Justification::centredRight); RF b (x + 36, r.getCentreY() - 4, 88, 8); g.setColour (Colour (0xff050506)); g.fillRoundedRectangle (b, 4); const float q = jlimit (0.0f, 1.0f, (m.v + 48) / 48); g.setColour (m.hold > -.1f ? Colour (0xffff3b30) : sp::pink); if (q > .01f) g.fillRoundedRectangle (b.withWidth (jmax (8.0f, b.getWidth() * q)), 4); }
    }
    SpiceProcessor& spp; float nameW = 190; int seed;
private:
    std::vector<std::unique_ptr<SpiceKnob>> dials; juce::StringArray others; bool linked = false; int wait = 0; Meter in, out;
};
} // namespace shx
