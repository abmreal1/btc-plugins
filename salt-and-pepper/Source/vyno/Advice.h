#pragma once
// Turns measurements into advice. These targets are starting points chosen by ear and convention: tune them here.
#include "Link.h"

namespace vyno
{
inline juce::String num (float v, int dp = 1, bool sign = true)
{
    const float r = std::round (v * std::pow (10.0f, (float) dp)) / std::pow (10.0f, (float) dp);
    return (r < 0 ? juce::String::fromUTF8 ("\xe2\x88\x92") : (sign && r > 0 ? juce::String ("+") : juce::String())) + juce::String (std::abs (r), dp);
}

struct Style { const char* name; float low, voc, high, width, lufs, hz, ratio, deess, sat; const char* icon; };
inline const std::array<Style, 9>& styles()
{
    static const std::array<Style, 9> s { {
        { "Hip-Hop / Rap", 0, 0, 0, 75, -9, 60, 3, -2, 12, "M4 18h16M4 18 3 7l5 4 4-7 4 7 5-4-1 11" },
        { "R&B", -.6f, .6f, -.3f, 72, -10, 70, 2.5f, -2.4f, 15, "M12 20C5 15 3 12 3 8.5a4.5 4.5 0 0 1 9-1.5 4.5 4.5 0 0 1 9 1.5c0 3.5-2 6.5-9 11.5" },
        { "Trap", 1.4f, -.4f, .6f, 80, -8, 45, 4, -2.2f, 18, "M12 3 3 8l9 5 9-5-9-5M3 12.5l9 5 9-5M3 17l9 5 9-5" },
        { "Pop", -1, 1, .9f, 85, -8.5f, 80, 4, -3, 8, "M12 3l2.7 5.8 6.3.8-4.6 4.3 1.2 6.3L12 17l-5.6 3.2 1.2-6.3L3 9.6l6.3-.8z" },
        { "Rock", -1.4f, -.9f, .3f, 78, -9.5f, 90, 4, -1.5f, 20, "M20 3l-8 8M18 2l4 4M12 11c-2-2-4-1-4.5 1C5 12 3 14 3 17s2 4 4 4 5-1 5-4c2-.5 3-3 0-6M8 16h.1" },
        { "Afrobeats", .4f, .2f, .5f, 82, -9, 55, 3, -2, 10, "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18M3 12h18M12 3c-5 5-5 13 0 18M12 3c5 5 5 13 0 18" },
        { "Gospel", -1.2f, 1.3f, .1f, 84, -11, 75, 2, -2.6f, 9, "M12 2v20M6 8h12" },
        { "Cinematic", .9f, -1.6f, -.6f, 95, -16, 40, 1.5f, -1, 5, "M3 10h18v11H3zM3 10 2.5 6 20 2.5l.7 3.8L3 10M8 5l3 3.3M14 3.8l3 3.3" },
        { "Custom", 0, 0, 0, 75, -9, 60, 3, -2, 12, "M3 6h10M17 6h4M15 3.5v5M3 12h4M11 12h10M9 9.5v5M3 18h10M17 18h4M15 15.5v5" } } };
    return s;
}

// Tonal balance of a finished master in third octaves, relative to 400 Hz - 3 kHz, before the style's own offsets.
inline float targetBand (int b, const Style& s)
{
    static const float base[numBands] { -4, 1, 4.5f, 6, 6, 5, 4, 3, 2.3f, 1.8f, 1.3f, 1, .6f, .3f, 0, 0, -.5f, -1, -1.6f, -2.3f, -3, -3.8f, -4.6f, -5.4f, -6.4f, -7.6f, -9.2f, -12 };
    const float hz = bandHz (b);
    const float lo = juce::jlimit (0.0f, 1.0f, std::log2 (280.0f / hz)), hi = juce::jlimit (0.0f, 1.0f, std::log2 (hz / 3200.0f));
    return base[b] + s.low * lo + s.high * hi;
}
inline float avgBands (const std::array<float, numBands>& v, float from, float to)
{
    float s = 0; int n = 0; for (int i = 0; i < numBands; ++i) if (bandHz (i) >= from * .95f && bandHz (i) <= to * 1.05f) { s += v[(size_t) i]; ++n; } return s / (float) std::max (1, n);
}
inline float mixLevel (const std::array<float, numBands>& bands) { return avgBands (bands, 400, 3150); }

struct Reading
{
    float seconds = 0, lufs = -100, inputLufs = -100, peak = -100, range = 0, width = 0, corr = 0;
    std::array<float, numBands> bands {};
    bool hasVocal = false; float vocal = 0;       // vocal loudness minus the mix's loudness, LU
    bool ready() const { return seconds >= 8; }
};
struct Diff { float low = 0, mud = 0, high = 0, voc = 0, width = 0, lufs = 0; bool hasVocal = false, mono = false; };
constexpr float kVocalUnderMix = -4.5f;

inline Diff compare (const Reading& r, const Style& s, float lufsTarget)
{
    std::array<float, numBands> d; const float mid = mixLevel (r.bands); std::array<float, numBands> t;
    for (int i = 0; i < numBands; ++i) t[(size_t) i] = targetBand (i, s);
    const float tm = mixLevel (t); for (size_t i = 0; i < numBands; ++i) d[i] = (r.bands[i] - mid) - (t[i] - tm);
    Diff o; o.low = avgBands (d, 40, 125); o.mud = avgBands (d, 200, 400); o.high = avgBands (d, 6300, 12500);
    o.hasVocal = r.hasVocal; o.voc = r.vocal - (kVocalUnderMix + s.voc); o.width = r.width - s.width; o.mono = r.width < 3; o.lufs = r.lufs - lufsTarget;
    return o;
}

enum Change { cEq, cComp, cDeess, cSat, cStereo, cLimit, cTune, numChanges };
struct Dest { int slot = -1; juce::String name, plugin; uint32_t mask = 0; Settings set = neutral(); };          // slot -1 = this master plugin
struct Advice
{
    juce::String title, action, value, sub;
    bool possible = false, needed = false;          // possible: there is somewhere to send it. needed: it would do something.
    std::vector<Dest> dests; float drive = 0;
};
struct Target { int slot; juce::String name, plugin; int role; uint32_t caps; int tune; bool named, muted; Settings now; };

inline std::array<Advice, numChanges> advise (const Diff& d, const Style& s, float strength, bool keepVocal, const std::vector<Target>& tracks, const Settings& master, float driveNow, bool limiterOn)
{
    std::array<Advice, numChanges> out;
    // Every plugin that can do the job, but only one per track: two EQs on one vocal must not both make the same cut.
    auto pick = [&] (std::initializer_list<int> roles, int setting)
    {
        std::vector<Target> v; auto abilities = [] (uint32_t c) { int n = 0; for (; c; c &= c - 1) ++n; return n; };
        for (auto& t : tracks)
        {
            if (t.muted || t.tune == 1 || (t.caps >> setting & 1) == 0 || std::find (roles.begin(), roles.end(), t.role) == roles.end()) continue;
            auto same = std::find_if (v.begin(), v.end(), [&] (const Target& o) { return o.role == t.role && o.named == t.named && (! t.named || o.name == t.name); });
            if (same == v.end()) v.push_back (t);
            else
            {   // prefer the one already doing this job, then the more specialised plugin
                const float def = neutral()[(size_t) setting]; const bool a = std::abs (same->now[(size_t) setting] - def) > .1f, b = std::abs (t.now[(size_t) setting] - def) > .1f;
                if (b != a ? b : abilities (t.caps) < abilities (same->caps)) *same = t;
            }
        }
        return v;
    };
    const Target self { -1, "Master", "Vyno Mix Assistant", Other, ~0u, 0, true, false, master };
    auto put = [&] (Advice& a, std::vector<Target> list, bool orMaster, int setting, float value, bool absolute, float lo, float hi)
    {
        if (list.empty() && orMaster) list.push_back (self);
        for (auto& t : list)
        {
            const float now = t.now[(size_t) setting], next = juce::jlimit (lo, hi, absolute ? value : now + value);
            auto it = std::find_if (a.dests.begin(), a.dests.end(), [&] (const Dest& x) { return x.slot == t.slot; });
            if (it == a.dests.end()) { a.dests.push_back ({}); it = std::prev (a.dests.end()); it->slot = t.slot; it->name = t.name; it->plugin = t.plugin; }
            it->mask |= 1u << setting; it->set[(size_t) setting] = next;
            const float tiny = setting == sSat || setting == sWidth || setting == sLowHz ? 1.5f : 0.15f;
            if (setting != sLowHz && std::abs (next - now) > tiny) a.needed = true;
            a.possible = true;
        }
    };
    const float k = strength; const juce::String dB (" dB");

    { auto& a = out[cEq]; a.title = "EQ";
      const float low = std::abs (d.low) >= .8f ? juce::jlimit (-6.0f, 6.0f, -d.low * k) : 0, high = std::abs (d.high) >= .8f ? juce::jlimit (-4.0f, 4.0f, -d.high * k) : 0, mud = std::abs (d.mud) >= 1.2f ? juce::jlimit (-4.0f, 4.0f, -d.mud * k) : 0;
      a.possible = true; auto first = [&] (std::vector<Target> x, int set) { return x.empty() ? pick ({ Beat }, set) : x; };
      if (low != 0)  { auto to = first (pick ({ Kick, Bass }, sLow), sLow); put (a, to, true, sLow, low, false, -9, 9); to.erase (std::remove_if (to.begin(), to.end(), [] (const Target& t) { return (t.caps >> sLowHz & 1) == 0; }), to.end()); put (a, to, a.dests.size() == 1 && a.dests[0].slot < 0, sLowHz, s.hz, true, 30, 150); }
      if (high != 0) put (a, first (pick ({ Hats, Snare, Melody }, sHigh), sHigh), true, sHigh, high, false, -6, 6);
      if (mud != 0)  put (a, first (pick ({ Melody }, sMud), sMud), true, sMud, mud, false, -6, 6);
      juce::StringArray parts; if (low != 0) parts.add (num (low) + dB + " at " + juce::String ((int) s.hz) + " Hz"); if (high != 0) parts.add (num (high) + dB + " at 10 kHz"); if (mud != 0) parts.add (num (mud) + dB + " at 320 Hz");
      a.action = low != 0 ? (low < 0 ? "Cut the low end" : "Lift the low end") : high != 0 ? (high < 0 ? "Soften the highs" : "Brighten the highs") : mud < 0 ? "Clear the low mids" : "Warm the low mids";
      if (parts.size() > 0) a.value = parts[0]; if (parts.size() > 1) a.sub = parts[1]; }

    { auto& a = out[cComp]; a.title = "Comp"; const float ratio = 1 + (s.ratio - 1) * k; auto lead = pick ({ Lead, Backing }, sRatio), level = pick ({ Lead, Backing }, sLevel);
      const float lift = d.hasVocal && ! keepVocal && std::abs (d.voc) >= .8f ? juce::jlimit (-5.0f, 5.0f, -d.voc * k) : 0;
      a.action = "Tighten vocals"; a.value = "Ratio " + juce::String (ratio, 1) + ":1";
      put (a, lead, false, sRatio, ratio, true, 1, 8); if (lift != 0) put (a, level, false, sLevel, lift, false, -12, 12);
      if (lead.empty() && level.empty()) a.sub = "Link a vocal first";
      else { if (lead.empty()) { a.action = "Balance the vocal"; a.value = lift != 0 ? num (lift) + dB : juce::String ("Level is right"); a.sub = "Add Lullaby Comp"; a.possible = true; } else a.sub = keepVocal ? juce::String ("Level stays put") : lift != 0 ? "Vocal " + num (lift) + dB : juce::String ("Level is right"); } }

    { auto& a = out[cDeess]; a.title = "De-Esser"; a.action = "Reduce sibilance"; a.value = "Up to " + num (s.deess * k) + dB; put (a, pick ({ Lead, Backing }, sDeess), false, sDeess, s.deess * k, true, -12, 0); a.sub = a.possible ? "Vocals only" : "Link a de-esser"; }

    { auto& a = out[cSat]; a.title = "Saturation"; auto to = pick ({ Snare, Melody }, sSat); if (to.empty()) to = pick ({ Beat }, sSat); const float v = s.sat * k * (to.empty() ? .5f : 1.0f);
      a.action = "Add warmth"; a.value = "+" + juce::String (juce::roundToInt (v)) + "%"; a.sub = "Soft tape style"; put (a, to, true, sSat, v, true, 0, 100); }

    { auto& a = out[cStereo]; a.title = "Stereo"; const float now = std::max (3.0f, d.width + s.width);
      a.action = d.width > 0 ? "Narrow the mix" : "Widen the mix"; a.sub = "Lows stay centred";
      if (d.mono) { a.value = "Mix is mono"; a.sub = "Pan something first"; }
      else { a.possible = true; const float ratio = 1 + (juce::jlimit (.6f, 1.6f, s.width / now) - 1) * k; a.value = num ((ratio - 1) * 100, 0) + (ratio < 1 ? "% width" : "% wider");
             if (std::abs (d.width) >= 8) { auto to = pick ({ Melody, Backing, Hats }, sWidth); if (to.empty()) to = pick ({ Beat }, sWidth); if (to.empty()) to.push_back (self); for (auto& t : to) put (a, { t }, false, sWidth, t.now[sWidth] * ratio, true, 0, 180); } } }

    { auto& a = out[cLimit]; a.title = "Limiter"; a.possible = true; const float target = -d.lufs * k;
      a.action = d.lufs > 0 ? "Lower loudness" : "Raise loudness"; a.drive = juce::jlimit (-18.0f, 18.0f, driveNow + target); a.value = num (target) + dB + (d.lufs > 0 ? "" : " louder"); a.sub = juce::String ("Ceiling ") + num (-1) + dB;
      a.needed = std::abs (d.lufs) >= .7f || ! limiterOn; if (std::abs (d.lufs) < .7f) { a.action = "Protect the peaks"; a.value = "Loudness is right"; a.drive = driveNow; } }

    { auto& a = out[cTune]; a.title = "Set up"; juce::StringArray names; int any = 0;       // plugins still at their default settings run their own Vyno.ai
      for (auto& t : tracks) { if (t.tune == 0 || t.muted) continue; ++any; a.possible = true; if (t.tune == 1) { a.needed = true; Dest x; x.slot = t.slot; x.name = t.plugin; x.plugin = t.plugin; a.dests.push_back (x); names.addIfNotAlreadyThere (t.plugin); } }
      a.action = "New plugins"; a.value = juce::String ((int) a.dests.size()) + (a.dests.size() == 1 ? " plugin" : " plugins"); a.sub = any == 0 ? juce::String ("None linked yet") : names.joinIntoString (", "); if (any == 0) a.value = "Reverb, tuning, FX"; }

    for (int i = 0; i < numChanges; ++i) { auto& a = out[(size_t) i]; if (a.possible && ! a.needed) { a.action = i == cTune ? "All set up" : "Already on target"; a.value = "No change needed"; a.sub = {}; } }
    return out;
}
} // namespace vyno
