// Crown Opto: tube-style optical leveller. Slower to grab and slower to let go than Slow Cure, with rounder tubes.
#include "Opto.h"
#include "Crown.h"
using namespace shx;
static std::vector<PDef> params()
{
    return { pf ("pr", "Peak Reduction", 0, 100, 0, 0, "", 0), pf ("gain", "Gain", -12, 30, 0, 0, "dB"), pc ("mode", "Mode", { "Compress", "Limit" }, 0), pf ("emph", "High Frequency Focus", 0, 100, 0, 0, "%", 0), pf ("warm", "Tubes", 0, 100, 30, 0, "%", 0), pc ("hum", "Mains Hum", { "Off", "50 Hz", "60 Hz" }, 0), pf ("mix", "Mix", 0, 100, 100, 0, "%", 0), pc ("vu", "Meter", { "Reduction", "Input", "Output" }, 0) };
}
static std::vector<Preset> presets()
{
    return { { "Vocals - Smooth", { { "pr", 46 }, { "gain", 4 } } }, { "Vocals - Up Close", { { "pr", 60 }, { "gain", 7 }, { "emph", 30 }, { "warm", 45 } } }, { "Vocals - After a Fast Comp", { { "pr", 32 }, { "gain", 2 }, { "warm", 20 } } }, { "Ad-libs - Held Still", { { "pr", 66 }, { "gain", 8 }, { "mode", 1 } } }, { "Bass - Rounded", { { "pr", 50 }, { "gain", 5 }, { "warm", 60 } } }, { "Keys - Soft Hands", { { "pr", 36 }, { "gain", 3 }, { "warm", 35 } } } };
}
class Ed : public SpiceEditor
{
public:
    Ed (Cure& c) : SpiceEditor (c, 1180, 500, 91), p (c)
    {
        nameW = 200; header(); auto& m = pad ({ 502, 78, 340, 196 }, [this] (Graphics& g, RF r, bool) { meter (g, r); }, {}, "How much it is turning down right now"); live.push_back (&m);
        dial ("pr", { 296, 82, 176, 202 }, "Peak reduction", "", false, true); dial ("gain", { 872, 82, 176, 202 }, "Gain", " dB", false, true); auto st = [] (Graphics& g, RF r, const String& s, bool on, bool h) { sp::button (g, r, s, on, h, 16); };
        segment ("mode", 0, { 1062, 104, 100, 38 }, "Compress", st); segment ("mode", 1, { 1062, 148, 100, 38 }, "Limit", st); const char* v[] { "GR", "In", "Out" }; for (int i = 0; i < 3; ++i) segment ("vu", i, { 560 + 76.0f * (float) i, 282, 72, 34 }, v[i], st); const char* h[] { "Off", "50 Hz", "60 Hz" }; for (int i = 0; i < 3; ++i) segment ("hum", i, { 308 + 70.0f * (float) i, 386, 66, 36 }, h[i], st);
        dial ("emph", { 566, 356, 78, 98 }, "High focus", "%", false).setTooltip ("Makes it react more to bright, sharp sounds"); dial ("warm", { 706, 356, 78, 98 }, "Tubes", "%", false); dial ("mix", { 846, 356, 78, 98 }, "Mix", "%", false); open();
    }
    void meter (Graphics& g, RF r)
    {
        g.setColour (Colour (0xff060607)); g.fillRoundedRectangle (r, 12); auto f = r.reduced (14); const int k = (int) p.vu->load(); const float v = k == 0 ? -p.gr.load() : lin2db ((k == 1 ? p.inVu : p.outVu).load()) + 14; needle += (jlimit (-24.0f, 4.0f, v) - needle) * .3f; const float cx = r.getCentreX(), cy = r.getBottom() + 64, R = 196; auto ang = [] (float d) { return juce::degreesToRadians (juce::jmap (std::pow ((d + 24) / 28, 1.7f), 0.0f, 1.0f, -42.0f, 42.0f)); }; const Colour ink (0xff2a1b10);
        juce::Graphics::ScopedSaveState ss (g); Path cl; cl.addRoundedRectangle (f, 6); g.reduceClipRegion (cl); g.setGradientFill ({ Colour (0xffffe2a8), cx, f.getBottom() - 20, Colour (0xffb07a3c), f.getX() - 20, f.getY() - 20, true }); g.fillRect (f); g.setColour (ink); g.strokePath (arc (cx, cy, R, ang (-24), ang (0)), juce::PathStrokeType (2.4f)); g.setColour (crown::red); g.strokePath (arc (cx, cy, R + 2, ang (0), ang (4)), juce::PathStrokeType (7));
        for (float d : { -20.f, -10.f, -7.f, -5.f, -3.f, -1.f, 0.f, 2.f, 4.f }) { const float a = ang (d); g.setColour (d > 0 ? crown::red : ink); g.drawLine (cx + std::sin (a) * R, cy - std::cos (a) * R, cx + std::sin (a) * (R + 10), cy - std::cos (a) * (R + 10), 2); text (g, d > 0 ? "+" + String ((int) d) : String ((int) d), { cx + std::sin (a) * (R + 23) - 18, cy - std::cos (a) * (R + 23) - 10, 36, 20 }, sans (15), d > 0 ? crown::red.darker (.2f) : ink); }
        const float a = ang (needle); g.setColour (juce::Colours::black.withAlpha (.25f)); g.drawLine (cx + 4, cy + 4, cx + std::sin (a) * (R + 6) + 4, cy - std::cos (a) * (R + 6) + 4, 3); g.setColour (Colour (0xff0d0806)); g.drawLine (cx, cy, cx + std::sin (a) * (R + 6), cy - std::cos (a) * (R + 6), 2.2f); crown::mark (g, { cx - 92, f.getBottom() - 44, 40, 30 }, 3.4f, ink); text (g, k == 0 ? String (p.gr.load(), 1) + " dB" : dbs (lin2db ((k == 1 ? p.inVu : p.outVu).load())) + " dB", { cx + 52, f.getBottom() - 42, 100, 30 }, round_ (22), ink);
    }
    void skin (Graphics& g) override
    {
        sp::panel (g, { 272, 64, 892, 264 }, false, 92); sp::panel (g, { 272, 340, 892, 124 }, false, 93); { juce::Graphics::ScopedSaveState ss (g); Path c; c.addRoundedRectangle (274, 342, 888, 120, 11); c.addRoundedRectangle (274, 66, 888, 260, 11); g.reduceClipRegion (c); crown::splat (g, 1130, 320, 150, 110, 5, .7f); crown::splat (g, 286, 74, 90, 46, 6, .5f); } crown::hoop (g, { 974, 346, 182, 116 }, .75f); crown::picture (g, { 16, 64, 244, 400 }, "playerA_jpg"); g.setColour (crown::red.withAlpha (.8f)); g.drawRoundedRectangle (16, 64, 244, 400, 11, 1.6f); text (g, "Mains hum", { 308, 358, 206, 22 }, sans (15), sp::salt);
    }
    Cure& p; float needle = 0;
};
juce::AudioProcessorEditor* Cure::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Cure ("Crown Opto", params(), presets(), { 11.0f, 6.0f, 62, 700, 250, 2.8f, 9, 20, 10, 2.4f, .34f }); }
