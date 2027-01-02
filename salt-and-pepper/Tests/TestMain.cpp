// Offline checks for every plugin: signal safety, presets, state, Vyno, mono/stereo, block sizes, speed, plus a UI screenshot.
#include "Ui.h"
#include <iostream>
using namespace shx;
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int fails = 0;
#define CHECK(c, msg) do { if (! (c)) { ++fails; std::cout << "  FAIL " << msg << "\n"; } else std::cout << "  ok   " << msg << "\n"; } while (0)
using Buf = juce::AudioBuffer<float>;

/** Sung/spoken test voice: glottal pulses through formants, vibrato, breaths, S sounds and pauses. */
struct Voice
{
    double sr, ph = 0, t = 0; Svf2 f1, f2, f3, sib; juce::Random r { 7 }; float level = 0.35f, noise = 0; std::function<double (double)> pitch;
    explicit Voice (double s) : sr (s) { f1.set (SvfCoef::BandPass, 600, 4, 0, s); f2.set (SvfCoef::BandPass, 1250, 6, 0, s); f3.set (SvfCoef::BandPass, 2800, 7, 0, s); sib.set (SvfCoef::BandPass, 7200, 1.5, 0, s); }
    float next()
    {
        const double f = pitch ? pitch (t) : 185.0 * std::pow (2.0, 0.25 / 12 * std::sin (2 * kPi * 5.2 * t)); ph += f / sr; ph -= std::floor (ph); t += 1 / sr;
        const double beat = std::fmod (t, 0.8); const bool s = ! pitch && beat > 0.62 && beat < 0.72, quiet = ! pitch && beat >= 0.72; const float wn = r.nextFloat() * 2 - 1;
        const float gl = ph < 0.6 ? (float) std::sin (kPi * ph / 0.6) * (float) (ph / 0.6) : 0.0f; const float e = quiet ? 0 : (float) (0.6 + 0.4 * std::sin (2 * kPi * 0.31 * t));
        const float x = (s || quiet) ? 0 : (gl - 0.19f) * e; const float v = 0.5f * x + 1.2f * f1.tick (0, x) + 0.9f * f2.tick (0, x) + 0.7f * f3.tick (0, x) + (s ? 0.75f * sib.tick (0, wn) : 0);
        return level * v + noise * wn;
    }
};
/** Drums, bass and chords in A minor at a chosen tempo. */
struct Song
{
    double sr, bpm, t = 0; juce::Random r { 3 }; explicit Song (double s, double b) : sr (s), bpm (b) {}
    float next()
    {
        const double beat = t * bpm / 60, fr = beat - std::floor (beat); const int b = (int) beat, bar = (b / 4) % 4; static const int root[] { 57, 53, 48, 52 }; static const int third[] { 3, 4, 4, 3 }; double x = 0, st = fr * 60 / bpm;
        x += 0.5 * std::exp (-st * 9) * std::sin (2 * kPi * (50 * st + 6 * (1 - std::exp (-st * 30)))); if (b % 2) x += 0.22 * std::exp (-st * 16) * (r.nextFloat() * 2 - 1); const double h = std::fmod (fr, 0.5) * 60 / bpm; x += 0.05 * std::exp (-h * 60) * (r.nextFloat() * 2 - 1);
        auto n = [&] (int m, double a) { const double f = 440 * std::pow (2, (m - 69) / 12.0); for (int k = 1; k < 5; ++k) x += a / k * std::sin (2 * kPi * f * k * t); }; n (root[bar] - 24, 0.13); n (root[bar], 0.05); n (root[bar] + third[bar], 0.05); n (root[bar] + 7, 0.05); t += 1 / sr; return (float) x * 0.7f;
    }
};
static void run (juce::AudioProcessor& p, Buf& b, int block = 256) { juce::MidiBuffer m; for (int i = 0; i < b.getNumSamples(); i += block) { const int n = jmin (block, b.getNumSamples() - i); Buf s (b.getArrayOfWritePointers(), b.getNumChannels(), i, n); p.processBlock (s, m); if (auto* q = dynamic_cast<SuiteProcessor*> (&p)) q->ear.update(); } }
template <typename G> static Buf make (G& g, double sr, double secs, int ch = 2) { Buf b (ch, (int) (sr * secs)); for (int i = 0; i < b.getNumSamples(); ++i) { const float x = g.next(); for (int c = 0; c < ch; ++c) b.setSample (c, i, x); } return b; }
static bool sane (const Buf& b, float lim = 8.0f) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > lim) return false; return true; }
[[maybe_unused]] static double tone (const Buf& b, int c, double f, double sr, int from, int len) { std::complex<double> s; double w = 0; for (int i = 0; i < len; ++i) { const double h = 0.5 - 0.5 * std::cos (2 * kPi * i / len); s += (double) b.getSample (c, from + i) * h * std::polar (1.0, -2 * kPi * f * i / sr); w += h; } return 2 * std::abs (s) / w; }
[[maybe_unused]] static Buf sine (double f, double a, double sr, double secs) { Buf b (2, (int) (sr * secs)); for (int i = 0; i < b.getNumSamples(); ++i) { const float x = (float) (a * std::sin (2 * kPi * f * i / sr)); b.setSample (0, i, x); b.setSample (1, i, x); } return b; }
[[maybe_unused]] static void layout (juce::AudioProcessor& p, int ch, double sr, int block) { p.releaseResources(); auto l = p.getBusesLayout(); l.inputBuses.getReference (0) = l.outputBuses.getReference (0) = ch == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); p.setBusesLayout (l); p.setRateAndBufferSizeDetails (sr, block); p.prepareToPlay (sr, block); }
[[maybe_unused]] static const char* modesName (int i) { static const char* n[] { "Pinch", "Dash", "Shake", "Crust" }; return n[i]; }
#if TEST_VynoSnap
 #include "SnapTests.h"
#endif
#include "Specific.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const bool dumpOnly = argc > 1 && String (argv[1]) == "--dump"; if (! dumpOnly) std::cout << SHX_TARGET << "\n"; const juce::File outDir (argc > 1 ? String (argv[1]) : String ("."));
    std::unique_ptr<juce::AudioProcessor> ap (createPluginFilter()); auto& p = dynamic_cast<SuiteProcessor&> (*ap);
    if (dumpOnly)   // for tools/make_catalog.py
    {
        juce::Array<juce::var> ps; for (auto& d : p.defs) { if (d.id == "bypass") continue; auto* o = new juce::DynamicObject(); o->setProperty ("id", d.id); o->setProperty ("name", d.name); o->setProperty ("lo", d.lo); o->setProperty ("hi", d.hi); o->setProperty ("def", d.def); if (d.unit.isNotEmpty()) o->setProperty ("unit", d.unit); if (d.kind == PDef::Bool) o->setProperty ("bool", true); if (! d.choices.isEmpty()) { juce::Array<juce::var> c; for (auto& s : d.choices) c.add (s); o->setProperty ("choices", c); } ps.add (juce::var (o)); }
        auto* r = new juce::DynamicObject(); r->setProperty ("name", p.title); r->setProperty ("params", ps); std::cout << juce::JSON::toString (juce::var (r), true) << std::endl; return 0;
    }
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (int ch : { 1, 2 }) { layout (p, ch, sr, 512); Voice v (sr); auto b = make (v, sr, 1.0, ch); run (p, b, sr == 48000 ? 37 : 512); CHECK (sane (b), "clean output at " << sr << " Hz, " << ch << " ch, latency " << p.getLatencySamples()); }
    bool ids = true, ps = true; layout (p, 2, 48000, 256);
    for (auto& pr : p.factory) { for (auto& [id, x] : pr.v) { bool f = false; for (auto& d : p.defs) if (d.id == id) f = x >= d.lo - 1e-4f && x <= d.hi + 1e-4f; if (! f) { ids = false; std::cout << "   bad preset value " << pr.name << ": " << id << "=" << x << "\n"; } } p.applyPreset (pr); Voice v (48000); auto b = make (v, 48000, 0.3); run (p, b); ps = ps && sane (b); }
    CHECK (ids, "every preset value is a real parameter in range (" << p.factory.size() << " presets)"); CHECK (ps, "every preset gives clean output");
    juce::Random r (11); bool fz = true; for (int k = 0; k < 40; ++k) { for (auto* q : p.getParameters()) if (r.nextInt (3) == 0) q->setValueNotifyingHost (r.nextFloat()); Voice v (48000); auto b = make (v, 48000, 0.12); run (p, b, 1 + r.nextInt (700)); if (! sane (b, 200)) { fz = false; break; } } CHECK (fz, "random parameter torture");
    juce::MemoryBlock mb; p.getStateInformation (mb); std::vector<float> a, c; for (auto& d : p.defs) a.push_back (p.get (d.id)); p.applyPreset ({ "x", {} }); p.setStateInformation (mb.getData(), (int) mb.getSize()); for (auto& d : p.defs) c.push_back (p.get (d.id)); bool same = true; for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i] - c[i]) > 1e-2f * jmax (1.0f, std::abs (a[i]))) { same = false; std::cout << "   " << p.defs[i].id << " " << a[i] << " -> " << c[i] << "\n"; } CHECK (same, "session save and recall");
    p.applyPreset ({ "Default", {} }); p.set ("bypass", 1); layout (p, 2, 48000, 256); { Voice v (48000); auto b = make (v, 48000, 0.5); Buf ref; ref.makeCopyOf (b); run (p, b); const int L = p.getLatencySamples(); float e = 0; for (int i = 4800; i < 20000; ++i) e = jmax (e, std::abs (b.getSample (0, i) - ref.getSample (0, i - L))); CHECK (e < 1e-6f, "bypass is bit-transparent and latency-aligned"); } p.set ("bypass", 0);
    layout (p, 2, 48000, 256); { Voice v (48000); Song s (48000, 120);
        const bool song = String (SHX_TARGET) == "SaltShaker"; auto b = song ? make (s, 48000, 10.0) : make (v, 48000, 5.0); const auto t0 = juce::Time::getMillisecondCounterHiRes(); run (p, b); const double ms = juce::Time::getMillisecondCounterHiRes() - t0; std::cout << "  CPU  " << String (ms / (b.getNumSamples() / 48.0) * 100, 2) << "% of one core\n"; }
    for (int k = 0; k < 6; ++k) { p.runVyno(); Voice v (48000); auto b = make (v, 48000, 0.6); run (p, b); if (k < 6) std::cout << "  vyno " << p.vynoText << "\n"; CHECK (sane (b, 4) && b.getMagnitude (9600, 9600) > 0.01f, "Vyno take " << k + 1 << " output is clean"); }
    specific (p, outDir);
    std::cout.flush();
    for (int view = 0; view < 2; ++view) {
      if (view == 0) { p.applyPreset (p.factory[jmin ((size_t) 2, p.factory.size() - 1)]); p.presetName = p.factory[jmin ((size_t) 2, p.factory.size() - 1)].name; }
      std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto* s = dynamic_cast<SuiteEditor*> (e.get()); if (view == 1) {
        p.runVyno(); s->toast.show (p.vynoText);
      }
      const bool song = String (SHX_TARGET) == "SaltShaker"; Voice v (48000); v.level = .16f; Song sg (48000, 120); layout (p, 2, 48000, 256); p.linkClient.tick (p, p.title); for (int c = 0; c < 2; ++c) { SuiteProcessor::take (p.inPeak, c); SuiteProcessor::take (p.outPeak, c); } for (int k = 0; k < 60; ++k) { auto b = song ? make (sg, 48000, 0.033) : make (v, 48000, 0.033); run (p, b); s->frame(); }
      s->setSize (s->W, s->H); auto img = s->createComponentSnapshot (s->getLocalBounds(), true, 1.0f); auto f = outDir.getChildFile (String (SHX_TARGET) + (view ? "_vyno" : "") + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); CHECK (f.getSize() > 10000, "editor renders to " << f.getFileName()); }
    std::cout << (fails ? "FAILED " : "PASSED ") << SHX_TARGET << " (" << fails << " failures)\n"; return fails;
}
