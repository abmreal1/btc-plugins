// Slow Cure: levelling compressor modelled on a light-dependent cell: quick grab, half the release fast, the rest slower the longer it has worked.
#include "Opto.h"
using namespace shx;
static std::vector<PDef> params()
{
    return { pf ("pr", "Peak Reduction", 0, 100, 0, 0, "", 0), pf ("gain", "Gain", -12, 30, 0, 0, "dB"), pc ("mode", "Mode", { "Compress", "Limit" }, 0), pf ("emph", "Treble Focus", 0, 100, 0, 0, "%", 0), pf ("cure", "Cure Time", 25, 400, 100, 100, "%", 0), pf ("warm", "Warmth", 0, 100, 15, 0, "%", 0), pf ("mix", "Mix", 0, 100, 100, 0, "%", 0), pc ("vu", "Meter", { "Reduction", "Input", "Output" }, 0) };
}
static std::vector<Preset> presets()
{
    return { { "Vocal - Steady", { { "pr", 48 }, { "gain", 4 }, { "emph", 20 } } }, { "Vocal - Pinned", { { "pr", 62 }, { "gain", 8 }, { "mode", 1 }, { "cure", 70 }, { "emph", 35 } } }, { "Vocal - Soft Singer", { { "pr", 38 }, { "gain", 3 }, { "cure", 160 }, { "warm", 25 } } }, { "Ad-libs - Flat", { { "pr", 70 }, { "gain", 10 }, { "mode", 1 } } }, { "808 - Even", { { "pr", 45 }, { "gain", 4 }, { "cure", 60 }, { "warm", 45 } } }, { "Guitar - Smooth", { { "pr", 42 }, { "gain", 4 }, { "cure", 130 } } }, { "Beat - Slow Glue", { { "pr", 32 }, { "gain", 2 }, { "cure", 200 }, { "mix", 80 } } } };
}
class Ed : public SpiceEditor
{
public:
    Ed (Cure& c) : SpiceEditor (c, 960, 560, 12), p (c)
    {
        nameW = 170; header(); auto& m = pad ({ 282, 84, 396, 214 }, [this] (Graphics& g, RF r, bool) { meter (g, r); }, {}, "How much it is turning down right now"); live.push_back (&m); auto& h = pad ({ 282, 306, 396, 64 }, [this] (Graphics& g, RF r, bool) { history (g, r); }, {}, "The last few seconds of gain reduction"); live.push_back (&h);
        dial ("pr", { 50, 96, 196, 218 }, "Peak reduction", "", false, true); dial ("gain", { 714, 96, 196, 218 }, "Gain", " dB", false, true); const char* n[] { "Compress", "Limit" }; for (int i = 0; i < 2; ++i) segment ("mode", i, { 46 + 104.0f * (float) i, 332, 100, 38 }, n[i], [] (Graphics& g, RF r, const String& s, bool on, bool hot) { sp::button (g, r, s, on, hot); }); const char* v[] { "GR", "In", "Out" }; for (int i = 0; i < 3; ++i) segment ("vu", i, { 712 + 68.0f * (float) i, 332, 64, 38 }, v[i], [] (Graphics& g, RF r, const String& s, bool on, bool hot) { sp::button (g, r, s, on, hot); });
        dial ("emph", { 60, 404, 84, 106 }, "Treble focus", "%", true).setTooltip ("Makes it react more to harsh, bright sounds"); dial ("cure", { 196, 404, 84, 106 }, "Cure time", "%", true).setTooltip ("How slowly the second half of the release lets go"); dial ("warm", { 680, 404, 84, 106 }, "Warmth", "%", true); dial ("mix", { 816, 404, 84, 106 }, "Mix", "%", true); open();
    }
    void meter (Graphics& g, RF r)
    {
        sp::screen (g, r, 14); const int k = (int) p.vu->load(); const float v = k == 0 ? -p.gr.load() : lin2db ((k == 1 ? p.inVu : p.outVu).load()) + 14; needle += (jlimit (-24.0f, 4.0f, v) - needle) * (v < needle ? .5f : .3f); const float cx = r.getCentreX(), cy = r.getBottom() + 62, R = 212; auto ang = [] (float d) { return juce::degreesToRadians (juce::jmap (std::pow ((d + 24) / 28, 1.7f), 0.0f, 1.0f, -46.0f, 46.0f)); }; { juce::Graphics::ScopedSaveState ss (g); Path cl; cl.addRoundedRectangle (r.reduced (2), 13); g.reduceClipRegion (cl); g.setGradientFill ({ sp::pink.withAlpha (.30f), cx, r.getBottom() + 10, sp::pink.withAlpha (0.0f), cx, r.getY() - 10, true }); g.fillRect (r);
            g.setColour (sp::salt); g.strokePath (arc (cx, cy, R, ang (-24), ang (0)), juce::PathStrokeType (2)); g.setColour (sp::pink); g.strokePath (arc (cx, cy, R + 2, ang (0), ang (4)), juce::PathStrokeType (6)); for (float d : { -20.f, -15.f, -10.f, -7.f, -5.f, -3.f, -1.f, 0.f, 2.f, 4.f }) { const float a = ang (d); g.setColour (d > 0 ? sp::pink : sp::salt); g.drawLine (cx + std::sin (a) * R, cy - std::cos (a) * R, cx + std::sin (a) * (R + 11), cy - std::cos (a) * (R + 11), 2); text (g, d > 0 ? "+" + String ((int) d) : String ((int) d), { cx + std::sin (a) * (R + 25) - 18, cy - std::cos (a) * (R + 25) - 10, 36, 20 }, sans (15), d > 0 ? sp::blush : sp::salt); }
            const float a = ang (needle); g.setColour (juce::Colours::black.withAlpha (.6f)); g.drawLine (cx + 3, cy + 4, cx + std::sin (a) * (R + 8) + 3, cy - std::cos (a) * (R + 8) + 4, 3); g.setColour (juce::Colours::white); g.drawLine (cx, cy, cx + std::sin (a) * (R + 8), cy - std::cos (a) * (R + 8), 2.4f); } static const char* nm[] { "dB of reduction", "Input level", "Output level" }; text (g, nm[k], { r.getX(), r.getBottom() - 58, r.getWidth(), 20 }, sans (15), sp::steel); text (g, k == 0 ? String (p.gr.load(), 1) : dbs (lin2db ((k == 1 ? p.inVu : p.outVu).load())), { r.getX(), r.getBottom() - 42, r.getWidth(), 34 }, round_ (26), juce::Colours::white);
    }
    void history (Graphics& g, RF r) { sp::screen (g, r); trail[(size_t) at] = p.gr; at = (at + 1) % (int) trail.size(); Path q; const float w = r.getWidth() - 12; q.startNewSubPath (r.getX() + 6, r.getY() + 5); for (size_t i = 0; i < trail.size(); ++i) q.lineTo (r.getX() + 6 + w * (float) i / (float) (trail.size() - 1), r.getY() + 5 + jmin (r.getHeight() - 10, trail[((size_t) at + i) % trail.size()] * 3.4f)); q.lineTo (r.getRight() - 6, r.getY() + 5); q.closeSubPath(); g.setGradientFill ({ sp::pink.withAlpha (.25f), 0, r.getY(), sp::pink, 0, r.getBottom(), false }); g.fillPath (q); }
    void skin (Graphics& g) override { sp::panel (g, { 16, 64, 928, 322 }, false, 31); sp::panel (g, { 16, 396, 928, 126 }, true, 15); sp::drift (g, 290, 520, 110, 42, true, -1, 7); sp::drift (g, 670, 520, 110, 42, false, 1, 8); sp::shaker (g, { 360, 392, 104, 130 }, true, .8f, 1, -.05f); sp::shaker (g, { 496, 392, 104, 130 }, false, .8f, 1, .05f); }
    Cure& p; float needle = 0; std::array<float, 160> trail {}; int at = 0;
};
juce::AudioProcessorEditor* Cure::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Cure ("Slow Cure", params(), presets(), { 2.5f, 1.2f, 55, 350, 260, 3.2f, 12, 16, 8, 1.6f, .22f }); }
