#pragma once
// Translates the Mix Assistant's nine settings into each plugin's own knobs.
#include "../vyno/Client.h"

namespace shx
{
struct LinkMap
{
    using P = std::function<float (const String&)>; using S = std::function<void (const String&, float)>;
    P get; S set; std::function<float()> loud, sib, crest;      // what the plugin's ear heard

    /** What each plugin can carry out. tune = has its own Vyno.ai that should set it up when it is still at default. */
    struct Info { uint32_t caps; bool tune; int role; };
    static Info info (const String& t)
    {
        using namespace vyno; auto b = [] (std::initializer_list<int> l) { uint32_t m = 0; for (int i : l) m |= 1u << i; return m; };
        if (t == "Lullaby Q6" || t == "Royal Q") return { b ({ sLow, sLowHz, sMud, sHigh, sLevel }), false, -1 };
        if (t == "Lullaby Comp")     return { b ({ sRatio, sLevel }), false, -1 };
        if (t == "Lullaby DeEsser")  return { b ({ sDeess }), false, Lead };
        if (t == "Lullaby M6")       return { b ({ sLow, sHigh, sLevel }), true, -1 };
        if (t == "Lullaby Vocals")   return { b ({ sLevel }), true, Lead };
        if (t == "CataTune")         return { b ({ sLevel }), true, Lead };
        if (t == "Shxyvons Fix")     return { b ({ sDeess, sSat, sLevel }), true, Lead };
        if (t == "Royal DynEQ")      return { b ({ sWidth, sLevel }), true, -1 };
        if (t == "Royal Limiter")    return { b ({ sRatio, sSat, sLevel }), false, -1 };
        if (t == "Alien Max")        return { b ({ sLow, sHigh, sSat, sLevel }), false, -1 };
        if (t == "Alien Stereo")     return { b ({ sWidth, sLevel }), false, -1 };
        if (t == "Vyno Beat Mixer")  return { b ({ sLow, sLowHz, sHigh, sSat, sLevel }), true, Beat };
        if (t == "Vyno Master" || t == "KittyKey") return { 0, true, Beat };
        if (t == "Vynos Convert")    return { 0, false, Other };
        return { 0, true, -1 };                                  // chorus, flanger, reverb, echo and anything added later
    }
    /** An EQ band the assistant may use: untouched ones are shaped first, ones already in use only get their gain moved. */
    float bandGet (const String& p, bool startsOff) const { return startsOff && get (p + "on") < .5f ? 0.0f : get (p + "g"); }
    void bandSet (const String& p, bool startsOff, const char* rangeId, float gain, int shape, float hz, float q, float lim) const
    {
        const bool unused = startsOff ? get (p + "on") < .5f : std::abs (get (p + "g")) < .05f && std::abs (get (p + rangeId)) < .05f;
        if (unused) { set (p + (startsOff ? "t" : "type"), (float) shape); set (p + "f", hz); set (p + "q", q); }
        set (p + "on", 1); set (p + "g", jlimit (-lim, lim, gain));
    }
    float read (const String& t, int k) const
    {
        using namespace vyno;
        if (t == "Lullaby Q6")      { if (k == sLow) return bandGet ("b1", false); if (k == sMud) return bandGet ("b2", false); if (k == sHigh) return bandGet ("b6", false); if (k == sLevel) return get ("out"); }
        if (t == "Royal Q")         { if (k == sLow) return bandGet ("b10", true); if (k == sMud) return bandGet ("b11", true); if (k == sHigh) return bandGet ("b12", true); if (k == sLevel) return get ("out"); }
        if (t == "Lullaby Comp")    { if (k == sRatio) return get ("thr") > -1 ? 1.0f : get ("ratio"); if (k == sLevel) return get ("trim"); }
        if (t == "Lullaby DeEsser" && k == sDeess) return get ("thr") > -1 ? 0.0f : -get ("range");
        if (t == "Lullaby M6")      { if (k == sLow) return get ("b1g"); if (k == sHigh) return get ("b4g"); if (k == sLevel) return get ("out"); }
        if (t == "Lullaby Vocals" && k == sLevel) return get ("out");
        if (t == "CataTune" && k == sLevel) return get ("vol");
        if (t == "Shxyvons Fix")    { if (k == sDeess) return get ("dson") > .5f ? -get ("ds") * .08f : 0.0f; if (k == sSat) return get ("ston") > .5f ? get ("st") : 0.0f; if (k == sLevel) return get ("out"); }
        if (t == "Royal DynEQ")     { if (k == sWidth) return get ("width"); if (k == sLevel) return get ("gout"); }
        if (t == "Royal Limiter")   { if (k == sRatio) return get ("cthr") > -1 || get ("con") < .5f ? 1.0f : get ("ratio"); if (k == sSat) return get ("sat"); if (k == sLevel) return get ("gain"); }
        if (t == "Alien Max")       { if (k == sLow) return get ("lpost"); if (k == sHigh) return get ("hpost"); if (k == sSat) return get ("xsat"); if (k == sLevel) return get ("xpre"); }
        if (t == "Alien Stereo")    { if (k == sWidth) { const float s = get ("sep"); return s < 0 ? 100 + s : 100 + s * 1.5f; } if (k == sLevel) return get ("vol"); }
        if (t == "Vyno Beat Mixer") { if (k == sLow) return get ("lo"); if (k == sLowHz) return get ("lof"); if (k == sHigh) return get ("hi"); if (k == sSat) return get ("warm"); if (k == sLevel) return get ("trim"); }
        return neutral()[(size_t) k];
    }
    void write (const String& t, uint32_t m, const vyno::Settings& v) const
    {
        using namespace vyno; auto has = [m] (int k) { return (m >> k & 1) != 0; }; const float hz = (has (sLowHz) ? v[sLowHz] : 60.0f) * 2.2f;
        // A ratio alone does nothing: put the threshold where it gives a sensible amount of control for this track's own level.
        auto comp = [&] (const char* thr, const char* ratio, const char* makeup, float r) { if (r < 1.05f) { set (thr, 0); set (ratio, r); return; } const float gr = jlimit (1.5f, 7.0f, r * 1.5f), th = jlimit (-50.0f, -3.0f, loud() + crest() * .55f - gr / (1 - 1 / r)); const bool fresh = get (thr) > -1; set (thr, th); set (ratio, r); if (fresh) set (makeup, get (makeup) + gr * .6f); };
        if (t == "Lullaby Q6")      { if (has (sLow)) bandSet ("b1", false, "r", v[sLow], 1, hz, .7f, 18); if (has (sMud)) bandSet ("b2", false, "r", v[sMud], 0, 320, .8f, 18); if (has (sHigh)) bandSet ("b6", false, "r", v[sHigh], 2, 6500, .7f, 18); if (has (sLevel)) set ("out", v[sLevel]); }
        if (t == "Royal Q")         { if (has (sLow)) bandSet ("b10", true, "d", v[sLow], 1, hz, .7f, 30); if (has (sMud)) bandSet ("b11", true, "d", v[sMud], 0, 320, .8f, 30); if (has (sHigh)) bandSet ("b12", true, "d", v[sHigh], 3, 6500, .7f, 30); if (has (sLevel)) set ("out", v[sLevel]); }
        if (t == "Lullaby Comp")    { if (has (sRatio)) comp ("thr", "ratio", "gain", v[sRatio]); if (has (sLevel)) set ("trim", v[sLevel]); }
        if (t == "Lullaby DeEsser") { if (v[sDeess] > -.3f) set ("thr", 0); else { if (get ("thr") > -1) set ("thr", jlimit (-75.0f, -4.0f, sib() + 4 + v[sDeess])); set ("range", -v[sDeess]); } }
        if (t == "Lullaby M6")      { if (has (sLow)) set ("b1g", v[sLow]); if (has (sHigh)) set ("b4g", v[sHigh]); if (has (sLevel)) set ("out", v[sLevel]); }
        if (t == "Lullaby Vocals" && has (sLevel)) set ("out", v[sLevel]);
        if (t == "CataTune" && has (sLevel)) set ("vol", v[sLevel]);
        if (t == "Shxyvons Fix")    { if (has (sDeess)) { set ("dson", 1); set ("ds", -v[sDeess] / .08f); } if (has (sSat)) { set ("ston", 1); set ("st", v[sSat]); } if (has (sLevel)) set ("out", v[sLevel]); }
        if (t == "Royal DynEQ")     { if (has (sWidth)) set ("width", v[sWidth]); if (has (sLevel)) set ("gout", v[sLevel]); }
        if (t == "Royal Limiter")   { if (has (sRatio)) { set ("con", 1); comp ("cthr", "ratio", "gain", v[sRatio]); } if (has (sSat)) set ("sat", v[sSat]); if (has (sLevel)) set ("gain", v[sLevel]); }
        if (t == "Alien Max")       { if (has (sLow)) set ("lpost", v[sLow]); if (has (sHigh)) set ("hpost", v[sHigh]); if (has (sSat)) set ("xsat", v[sSat]); if (has (sLevel)) set ("xpre", v[sLevel]); }
        if (t == "Alien Stereo")    { if (has (sWidth)) set ("sep", v[sWidth] < 100 ? v[sWidth] - 100 : (v[sWidth] - 100) / 1.5f); if (has (sLevel)) set ("vol", v[sLevel]); }
        if (t == "Vyno Beat Mixer") { if (has (sLowHz)) set ("lof", v[sLowHz]); if (has (sLow)) set ("lo", v[sLow]); if (has (sHigh)) set ("hi", v[sHigh]); if (has (sSat)) set ("warm", v[sSat]); if (has (sLevel)) set ("trim", v[sLevel]); }
    }
    /** Passes the assistant's style on before the plugin's own Vyno.ai runs. */
    void prepareAuto (const String& t, int style, float lufs) const
    {
        static const int master[] { 3, 1, 4, 2, 3, 3, 5, 5, 0 };     // Hip-Hop, R&B, Trap, Pop, Rock, Afrobeats, Gospel, Cinematic, Custom
        if (t == "Vyno Master") { set ("style", (float) master[jlimit (0, 8, style)]); set ("target", jlimit (-20.0f, -6.0f, lufs)); }
        if (t == "Vyno Beat Mixer") set ("mode", 1);
    }
};
} // namespace shx
