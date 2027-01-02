#pragma once
#include "Dsp.h"
#include "LinkMap.h"

namespace shx
{
//==============================================================================
struct PDef
{
    enum Kind { Float, Bool, Choice } kind = Float;
    String id, name; float lo = 0, hi = 1, def = 0, centre = 0; String unit; int dec = 1; float sym = 0; juce::StringArray choices;
};
inline PDef pf (String id, String name, float lo, float hi, float def, float centre = 0, String unit = {}, int dec = 1) { PDef p; p.id = id; p.name = name; p.lo = lo; p.hi = hi; p.def = def; p.centre = centre; p.unit = unit; p.dec = dec; return p; }
inline PDef pb (String id, String name, bool def) { PDef p; p.kind = PDef::Bool; p.id = id; p.name = name; p.def = def ? 1.0f : 0.0f; return p; }
inline PDef pc (String id, String name, juce::StringArray c, int def) { PDef p; p.kind = PDef::Choice; p.id = id; p.name = name; p.choices = c; p.def = (float) def; p.hi = (float) c.size() - 1; return p; }

struct Preset { String name; std::vector<std::pair<String, float>> v; };

//==============================================================================
/** Listens to what is playing and builds the picture Vyno.ai works from. */
class Listener
{
public:
    static constexpr int NB = 31;
    static float bandHz (int i) { return 20.0f * std::pow (2.0f, (float) i / 3.0f); }
    void prepare (double s) { sr = s; clear(); }
    void clear() { for (auto& b : power) b = 0; weight = 0; heard = 0; peak = 0; rmsHist.fill (0); histN = 0; sibHist.fill (0); sibN = 0; crestSum = 0; loudest = -100; }
    void push (const float* l, const float* r, int n) noexcept
    {
        scope.push (l, r, n);
        if (r) { float m = 0, s = 0; for (int i = 0; i < n; ++i) { const float a = l[i] + r[i], b = l[i] - r[i]; m += a * a; s += b * b; } mid = mid * 0.999f + m; side = side * 0.999f + s; }
    }
    void update()   // message thread
    {
        scope.pull ([this] (const float* mag, const float* wave)
        {
            constexpr int N = Scope::N, hop = N / 4; float p = 0, e = 0;
            for (int i = N - hop; i < N; ++i) { p = jmax (p, std::abs (wave[i])); e += wave[i] * wave[i]; }
            const float rms = lin2db (std::sqrt (e / (float) hop));
            if (rms < -60.0f) return;
            loudest = jmax (rms, loudest - 0.01f);
            peak = jmax (p, peak * 0.9995f);
            if (rms < loudest - 24.0f) return;                       // ignore pauses and room tone
            rmsHist[(size_t) jlimit (0, 79, (int) (rms + 70.0f))]++; ++histN; crestSum += lin2db (p) - rms;
            const double keep = histN > 400 ? 0.9975 : 1.0;          // about 10-20 s of memory
            weight = weight * keep + 1; heard += hop / sr;
            double sib = 0, body = 0;
            for (int b = 0; b < NB; ++b)
            {
                const float f = bandHz (b); const int lo = jmax (1, (int) (f * 0.8909f * N / sr)), hi = jmin (N / 2 - 1, jmax (lo + 1, (int) (f * 1.1225f * N / sr)));
                double s = 0; for (int k = lo; k < hi; ++k) s += (double) mag[k] * mag[k];
                s /= 3.0;                                            // Hann noise bandwidth and sine->rms
                power[(size_t) b] = power[(size_t) b] * keep + s;
                if (f > 4500 && f < 11000) sib += s; else if (f > 150 && f < 4000) body += s;
            }
            if (sib > body * 0.6) { sibHist[(size_t) jlimit (0, 79, (int) (10 * std::log10 (sib + 1e-12) + 70))]++; ++sibN; }
        });
    }
    double seconds() const { return heard; }
    bool ready() const { return heard > 1.5; }
    float band (int i) const { return weight > 0 ? (float) (10 * std::log10 (power[(size_t) i] / weight + 1e-12)) : -100.0f; }
    float at (float hz) const { const float x = jlimit (0.0f, NB - 1.001f, 3.0f * std::log2 (hz / 20.0f)); const int i = (int) x; return juce::jmap (x - (float) i, band (i), band (i + 1)); }
    float level (float pct) const { int c = 0; for (int i = 0; i < 80; ++i) { c += rmsHist[(size_t) i]; if (c >= histN * pct) return (float) i - 69.5f; } return -20; }
    float sibLevel() const { int c = 0; for (int i = 0; i < 80; ++i) { c += sibHist[(size_t) i]; if (sibN > 3 && c >= sibN * 0.7f) return (float) i - 69.5f; } return at (7000) + 6; }
    float sibShare() const { return histN > 0 ? (float) sibN / (float) histN : 0; }
    float peakDb() const { return lin2db (peak); }
    float crest() const { return histN > 0 ? crestSum / (float) histN : 12; }
    float width() const { return mid > 1e-6f ? jlimit (0.0f, 1.5f, std::sqrt (side / mid)) : 0; }
    /** Voices have next to nothing below 70 Hz; mixes and basses do. */
    bool looksLikeVocal() const { float top = -100; for (int i = 8; i < 20; ++i) top = jmax (top, band (i)); return at (55) < top - 14; }
    /** Difference against a well-balanced reference, overall level removed. Positive = too much. */
    float excess (float hz) const { return at (hz) - ref (hz, looksLikeVocal()) - offset(); }
    /** How far a frequency sticks out from its own neighbourhood: finds resonances rather than overall tilt. */
    float bump (float hz) const { return excess (hz) - 0.5f * (excess (hz / 1.9f) + excess (hz * 1.9f)); }
    float offset() const { const bool v = looksLikeVocal(); float s = 0; int n = 0; for (int i = v ? 9 : 5; i < 27; ++i) { s += band (i) - ref (bandHz (i), v); ++n; } return s / (float) n; }
    static float ref (float hz, bool vocal)
    {
        static const float vf[] { 60, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
        static const float vd[] { -24, -14, -8, -4, -1, 0, 0, -1, -1, -1.5f, -3, -5, -6.5f, -8, -9, -10, -11, -12, -13.5f, -15, -16, -17.5f, -20, -23, -29, -40 };
        static const float mf[] { 20, 31, 40, 50, 63, 100, 125, 250, 500, 1000, 2000, 4000, 8000, 12500, 16000, 20000 };
        static const float md[] { -20, -9, -4, -1, 0, -1, -2, -4.5f, -6, -8, -10, -12.5f, -16, -20, -25, -36 };
        const float* f = vocal ? vf : mf; const float* d = vocal ? vd : md; const int n = vocal ? 26 : 16;
        if (hz <= f[0]) return d[0] - 18 * std::log2 (f[0] / hz);
        for (int i = 1; i < n; ++i) if (hz <= f[i]) return d[i - 1] + (d[i] - d[i - 1]) * std::log2 (hz / f[i - 1]) / std::log2 (f[i] / f[i - 1]);
        return d[n - 1];
    }
private:
    double sr = 48000, weight = 0, heard = 0; std::array<double, NB> power {}; std::array<int, 80> rmsHist {}, sibHist {}; int histN = 0, sibN = 0; float peak = 0, crestSum = 0, loudest = -100, mid = 0, side = 0; Scope scope;
};

//==============================================================================
class SuiteProcessor : public juce::AudioProcessor, public vyno::LinkHost, private juce::Timer
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    SuiteProcessor (String displayName, std::vector<PDef> d, std::vector<Preset> pr, bool sidechain = false)
        : AudioProcessor (sidechain ? buses().withInput ("Sidechain", juce::AudioChannelSet::stereo(), false) : buses()),
          title (displayName), defs (withBypass (std::move (d))), factory (std::move (pr)), apvts (*this, &undo, "State", layout (defs))
    {
        for (auto& p : defs) raws[p.id] = apvts.getRawParameterValue (p.id);
        factory.insert (factory.begin(), Preset { "Default", {} });
        bypass = raws["bypass"]; startTimerHz (15);
    }
    ~SuiteProcessor() override { stopTimer(); }

    //== parameters
    std::atomic<float>* raw (const String& id) const { auto it = raws.find (id); jassert (it != raws.end()); return it->second; }
    float get (const String& id) const { return raw (id)->load(); }
    const PDef& def (const String& id) const { for (auto& p : defs) if (p.id == id) return p; jassertfalse; return defs[0]; }
    void set (const String& id, float plain)
    {
        if (auto* p = apvts.getParameter (id))
        {
            const float n = p->convertTo0to1 (jlimit (def (id).lo, def (id).hi, plain));
            if (std::abs (n - p->getValue()) > 1e-6f) { p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture(); }
        }
    }

    //== presets, A/B, undo
    struct Entry { String name; int factoryIndex; juce::File file; };
static juce::File presetRoot() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("BTC Studio"); }
    juce::File presetDir() const { return presetRoot().getChildFile (title); }
    std::vector<Entry> entries() const
    {
        std::vector<Entry> e; for (int i = 0; i < (int) factory.size(); ++i) e.push_back ({ factory[(size_t) i].name, i, {} });
        auto files = presetDir().findChildFiles (juce::File::findFiles, false, "*.shxpreset"); files.sort();
        files.addArray (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Shxyvon").getChildFile (title).findChildFiles (juce::File::findFiles, false, "*.shxpreset")); // saved before the maker name changed
        for (auto& f : files) e.push_back ({ f.getFileNameWithoutExtension(), -1, f }); return e;
    }
    String presetName { "Default" };
    void loadEntry (const Entry& e)
    {
        undo.beginNewTransaction ("Preset");
        if (e.factoryIndex >= 0) applyPreset (factory[(size_t) e.factoryIndex]);
        else if (auto xml = juce::parseXML (e.file)) { auto t = juce::ValueTree::fromXml (*xml); for (auto& d : defs) if (d.id != "bypass") { auto c = t.getChildWithProperty ("id", d.id); set (d.id, c.isValid() ? (float) c.getProperty ("value") : d.def); } }
        presetName = e.name;
    }
    void applyPreset (const Preset& pr)
    {
        for (auto& d : defs) { if (d.id == "bypass" || keepOnPreset (d.id)) continue; float v = d.def; for (auto& [id, x] : pr.v) if (id == d.id) v = x; set (d.id, v); }
       #if JUCE_DEBUG
        for (auto& [id, x] : pr.v) jassert (raws.count (id) == 1);
       #endif
    }
    void step (int dir) { auto e = entries(); int at = 0; for (int i = 0; i < (int) e.size(); ++i) if (e[(size_t) i].name == presetName) at = i; loadEntry (e[(size_t) ((at + dir + (int) e.size()) % (int) e.size())]); }
    void savePreset (const String& name) { auto f = presetDir(); f.createDirectory(); if (auto xml = apvts.copyState().createXml()) xml->writeTo (f.getChildFile (juce::File::createLegalFileName (name) + ".shxpreset")); presetName = name; }
    bool slotB = false;
    void toggleAB() { other[slotB ? 1 : 0] = snapshot(); slotB = ! slotB; auto& t = other[slotB ? 1 : 0]; if (! t.empty()) { undo.beginNewTransaction ("A/B"); restore (t); } }
    void copyAB() { other[slotB ? 0 : 1] = snapshot(); }
    juce::UndoManager undo { 60000, 60 };

    //== Vyno.ai
    Listener ear;
    int vynoTake = 0; String vynoText;
    /** Writes new settings into the parameters and returns a plain-language summary of what it did. */
    virtual String vyno (int take, juce::Random&) = 0;
    virtual bool vynoNeedsAudio() const { return true; }
    void runVyno()
    {
        ear.update();
        if (vynoNeedsAudio() && ! ear.ready()) { vynoText = "Vyno.ai hasn't heard enough yet. Play a few seconds of your track, then click again."; return; }
        undo.beginNewTransaction ("Vyno"); juce::Random r (juce::Time::currentTimeMillis()); vynoText = vyno (vynoTake++, r); presetName = "Vyno.ai take " + String (vynoTake);
    }

    //== link to the Vyno Mix Assistant
    vyno::LinkClient linkClient; int vynoStyle = -1;          // the assistant's style (index into vyno::styles()), -1 when the user clicked the button here
    void updateTrackProperties (const TrackProperties& t) override { linkClient.setTrackName (t.name); }
    uint32_t linkCaps() const override { return linkInfo.caps; }
    float linkGet (int k) const override { return linkMap().read (title, k); }
    void linkSet (uint32_t mask, const vyno::Settings& v) override { undo.beginNewTransaction ("Vyno Mix Assistant"); linkMap().write (title, mask, v); presetName = "Mix Assistant"; }
    int linkTune() const override { if (! linkInfo.tune) return 0; if (vynoTake > 0) return 2; for (auto& d : defs) if (std::abs (get (d.id) - d.def) > 1e-3f * jmax (1.0f, d.hi - d.lo)) return 2; return 1; }
    void linkAuto (int style, float lufs) override { linkMap().prepareAuto (title, style, lufs); vynoStyle = style; runVyno(); vynoStyle = -1; }
    std::vector<float> linkSave() const override { return snapshot(); }
    void linkLoad (const std::vector<float>& v) override { if (v.size() == defs.size()) { undo.beginNewTransaction ("Vyno Mix Assistant undo"); restore (v); } }
    int linkRole() const override { return linkInfo.role >= 0 ? linkInfo.role : ear.ready() ? (ear.looksLikeVocal() ? (int) vyno::Lead : (int) vyno::Melody) : (int) vyno::Other; }

    //== metering
    std::array<std::atomic<float>, 2> inPeak {}, outPeak {}; Scope scopeIn, scopeOut;
    static float take (std::array<std::atomic<float>, 2>& a, int c) { return a[(size_t) c].exchange (0.0f); }

    //== processing
    virtual void prepare (double sr, int block) = 0;
    virtual void render (juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>* sidechain) = 0;
    virtual bool keepOnPreset (const String&) const { return false; }
    virtual void slowTick() {}
    double rate = 48000;
    /** Host tempo when available, else 120. */
    std::atomic<float> hostBpm { 0 };

    void prepareToPlay (double sr, int block) override { rate = sr; ear.prepare (sr); linkClient.prepare (sr); prepare (sr, block); dry.setSize (2, block); wetMix = bypass->load() > 0.5f ? 0.0f : 1.0f; for (auto& d : dryRing) d.assign (1 << 15, 0.0f); dryPos = 0; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& io, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd; const int n = io.getNumSamples(); if (n == 0) return;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) hostBpm = (float) *b;
        auto main = getBusBuffer (io, true, 0); auto out = getBusBuffer (io, false, 0);
        const int nin = main.getNumChannels(), nout = out.getNumChannels(); if (nout == 0) return;
        for (int c = nin; c < nout; ++c) out.copyFrom (c, 0, out, 0, 0, n);
        for (int c = 0; c < nout; ++c) { auto* p = out.getWritePointer (c); for (int i = 0; i < n; ++i) if (! std::isfinite (p[i])) p[i] = 0; }
        auto* l = out.getReadPointer (0); auto* r = nout > 1 ? out.getReadPointer (1) : nullptr;
        for (int c = 0; c < 2; ++c) bump (inPeak[(size_t) c], out.getMagnitude (jmin (c, nout - 1), 0, n));
        scopeIn.push (l, r, n); ear.push (l, r, n);
        // dry path, delayed by the reported latency so bypass stays aligned
        dry.setSize (2, n, false, false, true); const int lat = getLatencySamples(), mask = (1 << 15) - 1;
        for (int c = 0; c < nout; ++c) { auto* s = out.getReadPointer (c); auto* d = dry.getWritePointer (c); auto& ring = dryRing[(size_t) c]; for (int i = 0; i < n; ++i) { ring[(size_t) ((dryPos + i) & mask)] = s[i]; d[i] = ring[(size_t) ((dryPos + i - lat) & mask)]; } }
        dryPos = (dryPos + n) & mask;
        const float want = bypass->load() > 0.5f || linkClient.compare ? 0.0f : 1.0f;
        juce::AudioBuffer<float> sc; const bool hasSc = getBusCount (true) > 1 && getBus (true, 1)->isEnabled(); if (hasSc) sc = getBusBuffer (io, true, 1);
        render (out, hasSc && sc.getNumChannels() > 0 ? &sc : nullptr);
        if (want < 1.0f || wetMix < 1.0f)
        {
            const float st = 1.0f / (float) (0.01 * rate); float w = wetMix;
            for (int i = 0; i < n; ++i) { w = want > w ? jmin (want, w + st) : jmax (want, w - st); for (int c = 0; c < nout; ++c) { auto* p = out.getWritePointer (c); p[i] = dry.getSample (c, i) * (1 - w) + p[i] * w; } }
            wetMix = w;
        }
        for (int c = 0; c < nout; ++c) { auto* p = out.getWritePointer (c); for (int i = 0; i < n; ++i) if (! std::isfinite (p[i])) p[i] = 0; }
        linkClient.audio (out.getArrayOfReadPointers(), nout, n, getPlayHead());
        for (int c = 0; c < 2; ++c) bump (outPeak[(size_t) c], out.getMagnitude (jmin (c, nout - 1), 0, n));
        scopeOut.push (out.getReadPointer (0), nout > 1 ? out.getReadPointer (1) : nullptr, n);
    }

    //== boilerplate
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto o = l.getMainOutputChannelSet(), i = l.getMainInputChannelSet(); using C = juce::AudioChannelSet;
        if (o != C::mono() && o != C::stereo()) return false; if (i != o && ! (i == C::mono() && o == C::stereo() && (l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled()))) return false;
        return l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled() || l.inputBuses[1] == C::mono() || l.inputBuses[1] == C::stereo();
    }
    const String getName() const override { return title; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const String&) override {}
    bool hasEditor() const override { return true; }
    void getStateInformation (juce::MemoryBlock& m) override { auto t = apvts.copyState(); t.setProperty ("preset", presetName, nullptr); t.setProperty ("ui", uiState, nullptr); t.setProperty ("vynoRole", linkClient.chosenRole, nullptr); if (auto x = t.createXml()) copyXmlToBinary (*x, m); }
    void setStateInformation (const void* d, int n) override { if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (apvts.state.getType())) { auto t = juce::ValueTree::fromXml (*x); presetName = t.getProperty ("preset", "Default").toString(); uiState = t.getProperty ("ui", "").toString(); linkClient.chosenRole = jlimit (-1, (int) vyno::Other, (int) t.getProperty ("vynoRole", -1)); apvts.replaceState (t); } }

    const String title; const std::vector<PDef> defs; std::vector<Preset> factory; std::map<String, std::atomic<float>*> raws; APVTS apvts; String uiState;
private:
    static BusesProperties buses() { return BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true); }
    static std::vector<PDef> withBypass (std::vector<PDef> d) { d.push_back (pb ("bypass", "Bypass", false)); return d; }
    static APVTS::ParameterLayout layout (const std::vector<PDef>& ds)
    {
        APVTS::ParameterLayout l;
        for (auto& d : ds)
        {
            const juce::ParameterID pid (d.id, 1);
            if (d.kind == PDef::Bool) l.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f));
            else if (d.kind == PDef::Choice) l.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name, d.choices, (int) d.def));
            else
            {
                juce::NormalisableRange<float> r (d.lo, d.hi); if (d.centre != 0 && d.centre > d.lo && d.centre < d.hi) r.setSkewForCentre (d.centre); if (d.sym > 0) r = { d.lo, d.hi, 0, d.sym, true };
                const int dec = d.dec; l.add (std::make_unique<juce::AudioParameterFloat> (pid, d.name, r, d.def, juce::AudioParameterFloatAttributes().withLabel (d.unit)
                    .withStringFromValueFunction ([dec] (float v, int) { if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -dec)) v = 0; return dec == 0 ? String (juce::roundToInt (v)) : String (v, dec); })
                    .withValueFromStringFunction ([] (const String& s) { const float v = s.getFloatValue(); return s.trim().endsWithIgnoreCase ("k") ? v * 1000.0f : v; })));
            }
        }
        return l;
    }
    std::vector<float> snapshot() const { std::vector<float> v; for (auto& d : defs) v.push_back (get (d.id)); return v; }
    void restore (const std::vector<float>& v) { for (size_t i = 0; i < defs.size(); ++i) set (defs[i].id, v[i]); }
    static void bump (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); }
    void timerCallback() override { ear.update(); slowTick(); linkClient.tick (*this, title); }
    const LinkMap::Info linkInfo { LinkMap::info (title) };
    LinkMap linkMap() const
    {
        auto* me = const_cast<SuiteProcessor*> (this); LinkMap m; m.get = [this] (const String& i) { return get (i); }; m.set = [me] (const String& i, float v) { me->set (i, v); };
        m.loud = [this] { return ear.ready() ? ear.level (0.8f) : -22.0f; }; m.sib = [this] { return ear.ready() ? ear.sibLevel() : -28.0f; }; m.crest = [this] { return ear.ready() ? ear.crest() : 12.0f; }; return m;
    }
    std::atomic<float>* bypass = nullptr; juce::AudioBuffer<float> dry; std::array<std::vector<float>, 2> dryRing; int dryPos = 0; float wetMix = 1; std::vector<float> other[2];
};
} // namespace shx
