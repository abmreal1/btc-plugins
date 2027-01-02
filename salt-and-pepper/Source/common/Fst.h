#pragma once
// Reads FL Studio .fst presets and .flp projects and turns the stock effects in them into presets for this suite.
// File layout as documented by the DawVert and PyFLP projects. Values whose scale FL doesn't publish are marked as estimates.
#include "Suite.h"
namespace shx
{
struct Converted
{
    String source, plugin, target, name, error; std::map<String, float> v; juce::StringArray exact, est, left; juce::File file, better;
    bool ok() const { return error.isEmpty(); }
};
struct Fst
{
    struct Item { String plugin, name; juce::MemoryBlock data; };
    /** Every plugin state found in the file. Never reads past the end, whatever the file contains. */
    static bool parse (const juce::MemoryBlock& mb, std::vector<Item>& out)
    {
        auto* d = static_cast<const juce::uint8*> (mb.getData()); const size_t n = mb.getSize(); if (n < 22 || std::memcmp (d, "FLhd", 4) != 0) return false;
        const size_t h = juce::ByteOrder::littleEndianInt (d + 4); if (h > n - 16 || std::memcmp (d + 8 + h, "FLdt", 4) != 0) return false; size_t p = 16 + h; const size_t e = jmin (n, p + (size_t) juce::ByteOrder::littleEndianInt (d + 12 + h)); Item cur; bool have = false;
        auto str = [&] (size_t at, size_t len) { String s; if (len > 1 && (len & 1) == 0 && d[at + 1] == 0) for (size_t i = 0; i + 1 < len; i += 2) { const auto c = (juce::juce_wchar) (d[at + i] | (d[at + i + 1] << 8)); if (c == 0) break; s += String::charToString (c); } else for (size_t i = 0; i < len && d[at + i]; ++i) s += String::charToString ((juce::juce_wchar) d[at + i]); return s; };
        while (p < e)
        {
            const int id = d[p++]; size_t len = id < 64 ? 1u : id < 128 ? 2u : id < 192 ? 4u : 0u; if (id >= 192) { int sh = 0; for (;;) { if (p >= e || sh > 28) return ! out.empty(); const auto b = d[p++]; len |= (size_t) (b & 127) << sh; sh += 7; if (b < 128) break; } } if (len > e - p) break;
            if (id == 201) { cur = {}; cur.plugin = str (p, len); have = true; } else if (id == 203 && have) cur.name = str (p, len); else if (id == 213 && have) { cur.data = juce::MemoryBlock (d + p, len); out.push_back (cur); have = false; } p += len;
        }
        return true;
    }
    using M = std::map<String, float>;
    /** Turns one plugin state into a preset, or explains why it can't. */
    static Converted convert (const Item& it)
    {
        Converted c; c.plugin = it.plugin; c.name = it.name; auto& v = c.v; const int n = (int) it.data.getSize() / 4; auto I = [&] (int i) { return i < n ? (int) juce::ByteOrder::littleEndianInt (static_cast<const char*> (it.data.getData()) + 4 * i) : 0; }; auto F = [&] (int i) { return (float) I (i); };
        auto need = [&] (int k) { if (n >= k) return true; c.error = "The preset is shorter than expected, so I left it alone."; return false; }; auto fail = [&] (const char* s) { c.error = s; return c; }; auto in = [&] (int i, int lo, int hi) { return I (i) >= lo && I (i) <= hi; }; static const char* odd = "The values don't look like this plugin's settings, so I left it alone."; auto db = [] (float x) { return x < 1 ? -80.0f : 40 * std::log10 (x / 1000); }; const String k = it.plugin.toLowerCase().trim();
        if (k == "fruity stereo enhancer" || k == "fruity balance")
        {
            const bool bal = k == "fruity balance"; if (! need (bal ? 2 : 6)) return c; if (! in (0, -128, 128) || ! in (1, 0, 320)) return fail (odd); c.target = "Alien Stereo"; v["pan"] = F (0) / 1.28f; v["vol"] = I (1) == 0 ? -60.0f : 20 * std::log10 (F (1) / 256); c.exact.add ("pan"); (I (1) == 256 ? c.exact : c.est).add ("volume"); if (bal) return c; if (! in (2, -96, 96) || ! in (3, -512, 512) || ! in (4, 0, 1) || ! in (5, 0, 2)) return fail (odd);
            v["sep"] = -F (2) / .96f; v["phase"] = F (3) * 500 / 512; v["pos"] = F (4); v["inv"] = F (5); c.exact.add ("invert"); (I (2) ? c.est : c.exact).add ("separation"); (I (3) ? c.est : c.exact).add ("phase offset"); c.est.add ("pre/post"); return c;
        }
        if (k == "fruity chorus")
        {
            if (! need (13)) return c; if (! in (1, 0, 1024) || ! in (2, 0, 5000) || ! in (3, 0, 1024) || ! in (4, 0, 5000) || ! in (5, 0, 5000) || ! in (6, 0, 5000) || ! in (10, 0, 100) || ! in (11, 0, 5000)) return fail (odd); c.target = "Alien Chorus"; v["delay"] = F (1) * 30 / 1024; v["depth"] = F (2) / 500; v["stereo"] = F (3) * 360 / 1024; for (int i = 0; i < 3; ++i) { v["f" + String (i + 1)] = F (4 + i) / 1000; v["w" + String (i + 1)] = (float) jlimit (0, 4, I (7 + i)); } v["ctype"] = (float) jlimit (0, 2, I (10)); v["cut"] = 20 * std::pow (1000.0f, F (11) / 5000); v["wet"] = I (12) > 0 ? 1.0f : 0.0f; c.exact.add ("delay"); c.exact.add ("stereo"); c.exact.add ("wet only"); c.est.addArray ({ "depth", "LFO speeds", "waves", "crossover" }); return c;
        }
        if (k == "fruity flangus")
        {
            if (! need (8)) return c; if (! in (0, 0, 9) || ! in (1, 0, 1024) || ! in (2, 0, 1024) || ! in (3, 0, 128) || ! in (4, 0, 128) || ! in (5, -128, 128) || ! in (6, -128, 128) || ! in (7, -128, 128)) return fail (odd); c.target = "Alien Flange"; v["ord"] = jmax (1.0f, F (0)); v["depth"] = F (1) / 10.24f; v["spd"] = .02f * std::pow (500.0f, F (2) / 1024); v["del"] = jmax (.1f, F (3) * 20 / 128); v["sprd"] = F (4) / 1.28f; v["cross"] = F (5) / 1.28f; v["dry"] = F (6) / 1.28f; v["wet"] = F (7) / 1.28f; c.exact.addArray ({ "order", "spread", "cross", "dry", "wet" }); c.est.addArray ({ "depth", "speed", "delay" }); return c;
        }
        if (k == "fruity limiter")
        {
            if (! need (19)) return c; const int hi[] { 2000, 1000, 2000, 10000, 8, 10000, 8, 10000, 1000, 1000, 1000, 10000, 10000, 8, 10000, 1000, 1000, 10000 }; for (int i = 0; i < 18; ++i) if (! in (i + 1, 0, hi[i])) return fail (odd); c.target = "Royal Limiter"; const float ce = db (F (3)); v["gain"] = jmax (-24.0f, db (F (1))); v["ceil"] = jlimit (-36.0f, 0.0f, ce); if (ce > .05f) c.left.add ("ceiling above 0 dB (held at 0)"); v["lat"] = F (4) * .1f; v["lrel"] = F (6) * .1f; v["lsus"] = F (8) * .1f; v["lca"] = jmax (1.0f, F (5)); v["lcr"] = jmax (1.0f, F (7)); v["cthr"] = jmax (-60.0f, db (F (9))); v["knee"] = F (10) * .024f; v["ratio"] = 1 + 29 * juce::square (F (11) / 1000); v["cat"] = F (12) * .1f; v["crel"] = F (13) * .1f; v["cc"] = jmax (1.0f, F (14)); v["csus"] = F (15) * .1f; v["ngain"] = db (F (16)); v["nthr"] = I (16) >= 1000 ? -90.0f : jmax (-90.0f, db (F (17))); v["nrel"] = F (18) * .1f; v["page"] = I (11) > 0 ? 1.0f : 0.0f; c.exact.add ("curves"); c.est.addArray ({ "gain", "ceiling", "threshold", "ratio", "knee", "attack and release", "gate" }); c.left.add ("saturation"); c.left.add ("sidechain routing"); return c;
        }
        if (k == "fruity compressor")
        {
            if (! need (7)) return c; if (! in (1, -600, 0) || ! in (2, 0, 300) || ! in (3, -300, 300) || ! in (4, 0, 4000) || ! in (5, 0, 4000) || ! in (6, 0, 8)) return fail (odd); c.target = "Royal Limiter"; static const float kn[] { 0, 6, 7, 15 }; v["cthr"] = F (1) / 10; v["ratio"] = jmax (1.0f, F (2) / 10); v["gain"] = jlimit (-24.0f, 24.0f, F (3) / 10); v["cat"] = F (4) / 10; v["crel"] = F (5); v["knee"] = kn[I (6) % 4]; v["lon"] = 0; v["page"] = 1; c.exact.addArray ({ "threshold", "ratio", "gain", "attack", "release" }); c.est.add ("knee"); if (I (3) > 240) c.left.add ("gain above 24 dB"); if (I (4) > 2000) c.left.add ("attack above 200 ms"); if (I (5) > 2000) c.left.add ("release above 2 s"); if (I (6) >= 4) c.left.add ("TCR release"); return c;
        }
        if (k == "fruity soft clipper")
        {
            if (! need (2)) return c; if (! in (0, 0, 127) || ! in (1, 0, 160)) return fail (odd); c.target = "Royal Limiter"; const float t = 20 * std::log10 (jmax (1.0f, F (0)) / 127), pg = 20 * std::log10 (jmax (1.0f, F (1)) / 128); v["ceil"] = jlimit (-36.0f, 0.0f, jmin (0.0f, t * .5f) + pg); v["gain"] = jlimit (-24.0f, 24.0f, pg); v["sat"] = 25; v["lat"] = .1f; v["lrel"] = 20; c.est.addArray ({ "threshold", "post gain", "clipping shape" }); return c;
        }
        const bool p2 = k == "fruity parametric eq 2", p1 = k == "fruity parametric eq", e7 = k == "fruity 7 band eq";
        if (e7)
        {
            if (! need (8)) return c; static const float f[] { 63, 250, 500, 1500, 3000, 5000, 8000 }; c.target = "Royal Q"; int b = 1; for (int i = 0; i < 7; ++i) { if (! in (1 + i, -1800, 1800)) return fail (odd); if (I (1 + i) == 0) continue; const String a = "b" + String (b++); v[a + "on"] = 1; v[a + "f"] = f[i]; v[a + "g"] = F (1 + i) / 100; v[a + "q"] = 1; v[a + "t"] = i == 0 ? 1.0f : i == 6 ? 3.0f : 0.0f; } c.exact.addArray ({ "gains", "frequencies" }); c.est.add ("band widths"); return c;
        }
        if (p1 || p2)
        {
            const int o = p2 ? 1 : 0; if (! need (o + 28 + (p2 ? 7 : 0))) return c; c.target = "Royal Q"; int b = 1; bool slopes = false; for (int i = 0; i < 7; ++i)
            {
                const int g = I (o + i), fr = I (o + 7 + i), w = I (o + 14 + i), t = I (o + 21 + i); if (std::abs (g) > 1800 || fr < 0 || fr > 65536 || w < 0 || w > 65536 || t < 0 || t > 7) return fail (odd); static const int ty[] { -1, 4, 6, 2, 5, 1, 0, 3 }; const int T = ty[t]; const bool gainy = T == 0 || T == 1 || T == 3; if (T < 0 || (gainy && g == 0)) continue;
                const float x = (float) fr / 65536, wd = (float) w / 65536, oc = (wd + .01f) * 3, r = std::pow (2.0f, oc); const String a = "b" + String (b++); v[a + "on"] = 1; v[a + "f"] = p2 ? 20 * std::pow (1000.0f, x) : 10 * std::pow (1600.0f, std::pow (x, .6f)); v[a + "g"] = gainy ? (float) g / 100 : 0.0f; v[a + "q"] = jlimit (.1f, 40.0f, T == 1 || T == 3 ? jmax (.3f, (1 - wd) * 1.2f) / .71f : T == 2 || T == 4 ? .71f * std::pow (2.0f, (.5f - wd) * 2) : std::sqrt (r) / (r - 1)); v[a + "t"] = (float) T; if (T == 2 || T == 4) { v[a + "s"] = (float) (p2 ? jlimit (0, 3, I (o + 28 + i)) : 1); slopes = true; }
            }
            if (p2 && n > 36 && in (36, -1800, 1800)) v["out"] = F (36) / 100; if (b == 1 && v["out"] == 0) c.left.add ("nothing: this EQ was flat"); c.exact.addArray ({ "band shapes", "frequencies", "gains" }); c.est.add ("band widths"); if (slopes) c.est.add ("filter slopes"); return c;
        }
        if (k == "fruity bass boost") { if (! need (3)) return c; if (! in (1, 0, 1024) || ! in (2, 0, 1024)) return fail (odd); c.target = "Royal Q"; v["b1on"] = 1; v["b1f"] = 30 * std::pow (6.0f, F (1) / 1024); v["b1g"] = F (2) * 12 / 1024; v["b1q"] = .9f; c.est.addArray ({ "frequency", "amount" }); return c; }
        if (k == "soundgoodizer")
        {
            if (! need (3)) return c; if (! in (1, 0, 3) || ! in (2, 0, 1000)) return fail (odd); c.target = "Alien Max"; const float a = F (2) / 1000; static const float P[4][4] { { 4, 5, 5, 10 }, { 6, 4, 6, 20 }, { 4, 7, 7, 25 }, { 7, 6, 4, 30 } }; const auto& q = P[I (1)]; const char* s[] { "l", "m", "h" }; for (int i = 0; i < 3; ++i) { const String b = s[i]; v[b + "thr"] = -24; v[b + "ceil"] = -24 * (1 - .55f * a); v[b + "g"] = q[i] * a; v[b + "at"] = i == 0 ? 12.0f : 4.0f; v[b + "rel"] = 100; v[b + "sat"] = q[3] * a; } v["xceil"] = -.3f; v["xthr"] = -4; v["xat"] = .5f; v["xrel"] = 80; v["lf"] = 200; v["hf"] = 3000; c.exact.add ("mode"); c.exact.add ("amount"); c.est.add ("the sound of each mode (FL keeps those secret)"); return c;
        }
        if (k == "maximus")
        {
            struct R { int lo, hi; }; std::vector<R> r { { 0, 65536 }, { 0, 1 }, { 0, 65536 }, { 0, 1 }, { 0, 10000 }, { 0, 1000 }, { -1, 65536 } }; for (int b = 0; b < 4; ++b) for (auto q : { R { 0, 3 }, R { 0, 2000 }, R { 0, 2000 }, R { -1000, 1000 }, R { -1000, 1000 }, R { 0, 2000 }, R { 0, 10000 }, R { 0, 10000 }, R { 1, 8 }, R { 0, 10000 }, R { 1, 8 }, R { 0, 10000 }, R { 0, 1 } }) r.push_back (q);
            const auto* raw = static_cast<const char*> (it.data.getData()); const int bytes = (int) it.data.getSize(); int at = -1, hits = 0; for (int o = 0; o + (int) r.size() * 4 <= bytes; ++o) { bool ok = true; for (size_t i = 0; i < r.size() && ok; ++i) { const int x = (int) juce::ByteOrder::littleEndianInt (raw + o + 4 * (int) i); ok = x >= r[i].lo && x <= r[i].hi; } if (ok) { at = o; ++hits; } } if (hits != 1) return fail ("Maximus stores its presets in a private layout I couldn't read safely in this one, so I didn't guess.");
            auto X = [&] (int i) { return (float) (int) juce::ByteOrder::littleEndianInt (raw + at + 4 * i); }; if (X (0) >= X (2)) return fail ("Maximus stores its presets in a private layout I couldn't read safely in this one, so I didn't guess."); c.target = "Alien Max"; v["lf"] = 20 * std::pow (1000.0f, X (0) / 65536); v["hf"] = 20 * std::pow (1000.0f, X (2) / 65536); v["slope"] = X (1); v["del"] = X (4) / 1000; v["mix"] = X (5) / 10; v["cut"] = X (6) <= 0 ? 0 : 20 * std::pow (1000.0f, X (6) / 65536); const char* s[] { "l", "m", "h", "x" };
            for (int b = 0; b < 4; ++b) { const int o = 7 + 13 * b; const String a = s[b]; v[a + "st"] = X (o); v[a + "pre"] = jmax (-24.0f, db (X (o + 1))); v[a + "post"] = jmax (-24.0f, db (X (o + 2))); v[a + "at"] = X (o + 6) / 10; v[a + "ca"] = X (o + 8); v[a + "rel"] = X (o + 9) / 10; v[a + "cr"] = X (o + 10); v[a + "sus"] = X (o + 11) / 10; v[a + "thr"] = 0; } c.est.addArray ({ "crossovers", "pre and post gain", "attack and release", "curves" }); c.left.add ("the drawn compression curves"); c.left.add ("saturation"); c.left.add ("stereo separation"); return c;
        }
        if (k == "fruity wrapper") return fail ("This one belongs to a VST from another company, which keeps its settings in its own private format.");
        c.error = "There's no Vyno.ai version of this plugin, so there's nothing to convert it to."; return c;
    }
    /** The "+ Vyno" version: the same idea with the common mix problems corrected. */
    static String improve (const String& target, M& v, float k)
    {
        juce::StringArray did; auto g = [&] (const String& id, float d) { auto i = v.find (id); return i == v.end() ? d : i->second; };
        if (target == "Alien Stereo") { if (std::abs (g ("phase", 0)) > 35) { v["phase"] = g ("phase", 0) > 0 ? 35.0f : -35.0f; did.add ("phase offset kept under an audible echo"); } if (g ("sep", 0) > 60) { v["sep"] = 60 + (g ("sep", 0) - 60) * (1 - k); did.add ("extreme width eased"); } if (g ("sep", 0) > -90) { v["mono"] = 130; did.add ("low end kept in the middle"); } }
        else if (target == "Alien Chorus") { if (g ("ctype", 0) != 0 || g ("cut", 320) < 180) { v["ctype"] = 0; v["cut"] = 250; did.add ("bass left dry so it stays solid"); } if (g ("depth", 2) > 4) { v["depth"] = 4 + (g ("depth", 2) - 4) * (1 - k * .7f); did.add ("less pitch wobble"); } if (g ("stereo", 0) < 90) { v["stereo"] = 90 + 60 * k; did.add ("wider sides"); } }
        else if (target == "Alien Flange") { if (std::abs (g ("cross", 0)) > 80) { v["cross"] = g ("cross", 0) > 0 ? 80.0f : -80.0f; did.add ("runaway feedback tamed"); } v["sprd"] = jmax (g ("sprd", 40), 45 + 20 * k); v["safe"] = 1; did.add ("more spread"); did.add ("safe output on"); }
        else if (target == "Royal Limiter") { v["ceil"] = jmin (-1.0f, g ("ceil", 0)); v["lon"] = 1; v["knee"] = jmax (6.0f, g ("knee", 6)); did.add ("ceiling at -1 dB or lower, so streaming can't clip it"); did.add ("softer knee"); if (g ("ratio", 1) > 1.01f && g ("cat", 8) < 1) { v["cat"] = 1 + 2 * k; did.add ("attack slowed so words keep their punch"); } }
        else if (target == "Royal Q") { bool eased = false, cut = false; for (int i = 1; i <= 7; ++i) { const String a = "b" + String (i); if (g (a + "on", 0) < .5f) continue; float x = g (a + "g", 0); if (x > 4) { x = 4 + (x - 4) * (1 - .5f * k); eased = true; } if (x < -10) { x = -10 + (x + 10) * (1 - .5f * k); eased = true; } v[a + "g"] = x; if (g (a + "t", 0) == 2) cut = true; const float f = g (a + "f", 1000); if (x > 2 && f > 2000 && f < 9000 && g (a + "t", 0) == 0) { v[a + "d"] = -x * .7f * k; v[a + "h"] = -26; did.addIfNotAlreadyThere ("bright boosts back off when the track gets harsh"); } } if (eased) did.add ("oversized moves eased"); if (! cut) { v["b8on"] = 1; v["b8f"] = 28; v["b8g"] = 0; v["b8q"] = .71f; v["b8t"] = 2; v["b8s"] = 1; did.add ("rumble below 28 Hz removed"); } }
        else if (target == "Alien Max") { v["xceil"] = jmin (-1.0f, g ("xceil", 0)); v["xst"] = 0; v["del"] = jmax (1.0f, g ("del", 0)); did.add ("ceiling at -1 dB or lower"); did.add ("a little look-ahead for cleaner peaks"); if (g ("cut", 0) < 5) { v["cut"] = 25; did.add ("rumble removed"); } }
        return did.joinIntoString (", ");
    }
    static juce::File write (const String& target, const String& name, const M& v)
    {
        juce::ValueTree t ("State"); for (auto& [id, x] : v) { juce::ValueTree c ("PARAM"); c.setProperty ("id", id, nullptr); c.setProperty ("value", x, nullptr); t.appendChild (c, nullptr); } auto dir = SuiteProcessor::presetRoot().getChildFile (target); if (! dir.createDirectory()) return {}; auto xml = t.createXml(); const String txt = xml->toString(), base = juce::File::createLegalFileName (name).substring (0, 90).trim();
        for (int i = 1; i < 1000; ++i) { auto f = dir.getChildFile (base + (i > 1 ? " " + String (i) : String()) + ".shxpreset"); if (f.existsAsFile()) { if (f.loadFileAsString().replace ("\r", "") == txt.replace ("\r", "")) return f; continue; } return f.replaceWithText (txt) ? f : juce::File(); } return {};
    }
    static std::vector<Converted> run (const juce::File& f, bool better, float strength)
    {
        std::vector<Converted> r; auto bad = [&] (String s) { Converted c; c.source = f.getFileName(); c.error = s; r.push_back (c); return r; }; if (f.getSize() > 256 * 1024 * 1024) return bad ("This file is too big to be a preset or project."); juce::MemoryBlock m; if (! f.loadFileAsData (m)) return bad ("I couldn't open this file."); std::vector<Item> it; if (! parse (m, it)) return bad ("This isn't an FL Studio preset (.fst) or project (.flp)."); if (it.empty()) return bad ("There are no plugin settings in this file.");
        const bool proj = f.hasFileExtension ("flp"); for (auto& i : it) { auto c = convert (i); if (proj && ! c.ok()) continue; c.source = f.getFileName(); const String base = f.getFileNameWithoutExtension(); c.name = proj || it.size() > 1 ? base + " - " + (i.name.isNotEmpty() ? i.name : i.plugin) : base; if (c.ok()) { c.file = write (c.target, c.name, c.v); if (c.file == juce::File()) c.error = "I couldn't save the new preset. Check that your disk isn't full or locked."; else if (better) { auto v = c.v; improve (c.target, v, strength); c.better = write (c.target, c.name + " + Vyno", v); } } r.push_back (c); }
        if (r.empty()) return bad ("I found no stock effects I can convert in this project."); return r;
    }
};
}
