// Vyno Snap: drop a picture of any plugin's settings; get presets for the BTC plugins that do the same job.
#include "Spice.h"
#include "Snap.h"
using namespace shx;
static std::vector<PDef> params() { return { pb ("better", "Also save + Vyno versions", true) }; }
static std::vector<Preset> presets() { return { { "Exact copies only", { { "better", 0 } } } }; }
class SnapPlugin : public SpiceProcessor, private juce::Thread
{
public:
    SnapPlugin() : SpiceProcessor ("Vyno Snap", params(), presets(), 0), Thread ("Vyno Snap") {}
    ~SnapPlugin() override { cancel(); stopThread (20000); }
    void prepare (double, int) override {}
    void render (juce::AudioBuffer<float>&, const juce::AudioBuffer<float>*) override {}
    void linkWrite (uint32_t, const vyno::Settings&) override {}
    int linkTune() const override { return 0; }
    bool vynoNeedsAudio() const override { return false; }
    juce::Image picture; Snap::Result result; bool reading = false; int version = 0;
    bool show (const juce::File& f) { if (f.getSize() > 60 * 1024 * 1024) return false; auto im = juce::ImageFileFormat::loadFrom (f); if (! im.isValid() || im.getWidth() < 40 || im.getHeight() < 40) return false; picture = im; result = {}; ++version; return true; }
    void read() { if (reading || ! picture.isValid()) return; key = KeyBox::load(); if (key.isEmpty()) { result = {}; result.error = "To read pictures here, add your own Claude key with the Claude key button. Or use Copy question and Paste answer with the Claude app; no key needed."; ++version; return; } body = Snap::request (Snap::encode (picture)); reading = true; ++version; startThread(); }
    void paste (const String& t) { result = Snap::parse (t); ++version; }
    int saveAll() { int n = 0; const bool b = get ("better") > .5f; for (auto& m : result.mods) n += Snap::save (m, b); ++version; return n; }
    String vyno (int, juce::Random&) override { if (result.mods.empty()) return "Drop a picture of a plugin's settings first. Once I've read it, I'll save your presets plus an improved version of each."; set ("better", 1); const int n = saveAll(); int k = 0; for (auto& m : result.mods) k += m.better != juce::File(); return "Saved " + String (n) + (n == 1 ? " preset" : " presets") + (k > 0 ? " and " + String (k) + " improved \"+ Vyno\" " + (k == 1 ? "copy" : "copies") : String()) + ". Open the plugin and look under My presets."; }
    juce::AudioProcessorEditor* createEditor() override;
private:
    void cancel() { signalThreadShouldExit(); const juce::ScopedLock l (lock); if (web != nullptr) web->cancel(); }
    void run() override
    {
        Snap::Result r; { const juce::ScopedLock l (lock); web = std::make_unique<juce::WebInputStream> (juce::URL ("https://api.anthropic.com/v1/messages").withPOSTData (body), true); web->withExtraHeaders ("content-type: application/json\r\nx-api-key: " + key + "\r\nanthropic-version: 2026-10-21").withConnectionTimeout (120000); } key = {}; body = {};
        if (threadShouldExit()) return; if (! web->connect (nullptr) || web->getStatusCode() == 0) r.error = "I couldn't reach Claude. Check your internet connection."; else { const auto text = web->readEntireStreamAsString(); if (threadShouldExit()) return; r = Snap::http (text, web->getStatusCode()); } { const juce::ScopedLock l (lock); web.reset(); next = r; } done = true;
    }
    void slowTick() override { if (done.exchange (false)) { const juce::ScopedLock l (lock); result = next; reading = false; ++version; } }
    String key, body; juce::CriticalSection lock; std::unique_ptr<juce::WebInputStream> web; Snap::Result next; std::atomic<bool> done { false };
};
class Ed : public SpiceEditor, public juce::FileDragAndDropTarget
{
public:
    Ed (SnapPlugin& q) : SpiceEditor (q, 1120, 700, 27), p (q)
    {
        nameW = 190; header(); drop = &pad ({ 32, 80, 430, 400 }, [this] (Graphics& g, RF r, bool h) { paintDrop (g, r, h); }, [this] { choose(); }, "Drop a screenshot here, or click to choose one"); live.push_back (drop);
        auto btn = [this] (RF r, String s, std::function<void()> c, String tip, bool on = false) -> Pad& { return pad (r, [s, on] (Graphics& g, RF b, bool h) { sp::button (g, b, s, on, h, 16); }, std::move (c), tip); };
        auto& rd = btn ({ 32, 492, 214, 44 }, "", [this] { p.read(); }, "Sends this picture to Claude with your key and reads the settings"); rd.draw = [this] (Graphics& g, RF r, bool h) { sp::button (g, r, p.reading ? "Reading..." : "Read picture", p.picture.isValid() && ! p.reading, h, 18); }; live.push_back (&rd); btn ({ 252, 492, 210, 44 }, "Claude key", [this] { askKey(); }, "Add, change or remove your own Claude API key. It stays on this computer.");
        btn ({ 32, 588, 214, 40 }, "1. Copy question", [this] { juce::SystemClipboard::copyTextToClipboard (Snap::forPasting()); toast.show ("Copied. In the Claude app, attach your screenshot, paste this and send. Then copy the whole reply, come back and press Paste answer."); }, "Copies the question, so you can ask in the Claude app"); btn ({ 252, 588, 210, 40 }, "2. Paste answer", [this] { p.paste (juce::SystemClipboard::getTextFromClipboard()); top_ = 0; }, "Paste the reply you copied from the Claude app");
        rows = &pad ({ 494, 80, 598, 484 }, [this] (Graphics& g, RF r, bool) { table (g, r); }, {}, "Click a value to fix it, or a preset name to rename it"); rows->click = [this] { clicked(); }; rows->wheel = [this] (const juce::MouseEvent&, float d) { scroll (d > 0 ? -2 : 2); }; live.push_back (rows);
        toggle ("better", { 494, 580, 210, 46 }, "", [] (Graphics& g, RF r, const String&, bool on, bool h) { sp::button (g, r, on ? "+ Vyno copies: on" : "+ Vyno copies: off", on, h, 16); }).setTooltip ("Also saves an improved version of each preset"); btn ({ 712, 580, 170, 46 }, "Preset folder", [] { auto f = SuiteProcessor::presetRoot(); f.createDirectory(); f.revealToUser(); }, "Show where presets are saved"); auto& sv = btn ({ 890, 580, 202, 46 }, "", [this] { if (p.result.mods.empty()) return; const int n = p.saveAll(); toast.show (n == (int) p.result.mods.size() ? "Saved. Open " + names() + " and look under My presets." : "I couldn't save everything. Check that your disk isn't full or locked."); }, "Saves these into each plugin's own preset menu"); sv.draw = [this] (Graphics& g, RF r, bool h) { sp::button (g, r, "Save presets", ! p.result.mods.empty(), h, 18); }; live.push_back (&sv); open();
    }
    String names() const { juce::StringArray s; for (auto& m : p.result.mods) s.addIfNotAlreadyThere (m.target); return s.joinIntoString (", ").replace (", " + s[s.size() - 1], s.size() > 1 ? " and " + s[s.size() - 1] : ", " + s[s.size() - 1]); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; } void fileDragEnter (const juce::StringArray&, int, int) override { over = true; } void fileDragExit (const juce::StringArray&) override { over = false; } void filesDropped (const juce::StringArray& f, int, int) override { over = false; for (auto& x : f) if (take (juce::File (x))) return; toast.show ("I couldn't open that as a picture. PNG and JPEG screenshots work."); }
    bool take (const juce::File& f) { if (p.reading || ! p.show (f)) return false; top_ = 0; if (KeyBox::load().isNotEmpty()) p.read(); return true; }
    void choose() { fc = std::make_unique<juce::FileChooser> ("Choose a picture of plugin settings", juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.png;*.jpg;*.jpeg;*.gif"); fc->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, s = safe()] (const juce::FileChooser& c) { if (s && c.getResult().existsAsFile() && ! take (c.getResult())) toast.show ("I couldn't open that as a picture. PNG and JPEG screenshots work."); }); }
    void ask (const String& title, const String& msg, const String& now, std::function<void (String)> ok, bool secret = false) { auto* w = new juce::AlertWindow (title, msg, juce::MessageBoxIconType::NoIcon, this); w->addTextEditor ("t", now, {}, secret); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey)); w->enterModalState (true, juce::ModalCallbackFunction::create ([w, ok, s = safe()] (int r) { if (s && r == 1) ok (w->getTextEditorContents ("t")); }), true); }
    void askKey() { ask ("Claude key", "Paste your own Claude API key. It is kept on this computer and only used to read the pictures you drop here. Pictures are sent to Anthropic, and Anthropic bills your key for each one. Leave it empty to remove the key.", {}, [this] (String k) { toast.show (KeyBox::save (k) ? (k.trim().isEmpty() ? "Key removed." : "Key saved. Press Read picture.") : "The key couldn't be saved on this computer. Copy question and Paste answer work without one."); }, true); }
    void paintDrop (Graphics& g, RF r, bool h)
    {
        r = r.reduced (2); sp::screen (g, r, 14); if (p.picture.isValid()) { g.drawImage (p.picture, r.reduced (12), juce::RectanglePlacement::centred); if (p.reading) { g.setColour (juce::Colours::black.withAlpha (.62f)); g.fillRoundedRectangle (r, 14); t += .12f; for (int i = 0; i < 3; ++i) sp::led (g, r.getCentreX() - 30 + 30.0f * (float) i, r.getCentreY(), 8, (int) (t * 1.4f) % 3 == i); text (g, "Reading the settings", r.withTrimmedTop (r.getHeight() * .56f).withHeight (30), round_ (21), juce::Colours::white); } }
        else { sp::shaker (g, { r.getCentreX() - 128, r.getY() + 46, 120, 164 }, true, .8f, over ? 1.5f : 1, -.05f); sp::shaker (g, { r.getCentreX() + 8, r.getY() + 46, 120, 164 }, false, .8f, over ? 1.5f : 1, .05f); text (g, over ? "Let go!" : "Drop a picture of any plugin", r.withTrimmedTop (236).withHeight (38), round_ (26), juce::Colours::white); text (g, "A clear screenshot works best. Click to choose a file.", r.withTrimmedTop (276).withHeight (26), sans (17), sp::steel); }
        Path q, d; q.addRoundedRectangle (r.reduced (5), 11); const float ds[] { 11, 8 }; juce::PathStrokeType (2.2f).createDashedStroke (d, q, ds, 2); g.setColour (over || h ? sp::blush : sp::pink.withAlpha (p.picture.isValid() ? .35f : .9f)); g.fillPath (d);
    }
    struct Row { int kind, mod, val; }; std::vector<Row> list() const { std::vector<Row> r; for (int m = 0; m < (int) p.result.mods.size(); ++m) { r.push_back ({ 0, m, 0 }); for (int v = 0; v < (int) p.result.mods[(size_t) m].values.size(); ++v) r.push_back ({ 1, m, v }); if (! p.result.mods[(size_t) m].est.isEmpty() || ! p.result.mods[(size_t) m].left.isEmpty()) r.push_back ({ 2, m, 0 }); } return r; }
    static constexpr float H0 = 86, RH = 30; int fit() const { return (int) ((484 - H0 - 8) / RH); } void scroll (int d) { top_ = jlimit (0, jmax (0, (int) list().size() - fit()), top_ + d); }
    void table (Graphics& g, RF r)
    {
        sp::screen (g, r, 12); const auto& q = p.result; if (q.mods.empty()) { if (! q.ok()) { g.setColour (sp::blush); g.setFont (sans (20)); g.drawFittedText (q.error, r.reduced (40, 60).toNearestInt(), Justification::centred, 8, 1.0f); } else { text (g, "Your presets show up here", r.withTrimmedTop (150).withHeight (40), round_ (26), juce::Colours::white); g.setColour (sp::steel); g.setFont (sans (18)); g.drawFittedText ("Vyno reads the picture, picks the BTC plugins that do the same job and fills in their settings. Check the values, fix any it misread, then save.", r.reduced (70, 0).withTrimmedTop (196).withHeight (90).toNearestInt(), Justification::centredTop, 4, 1.0f); } return; }
        text (g, q.plugin + (q.maker.isNotEmpty() ? "  by " + q.maker : String()), r.reduced (18, 0).withTrimmedTop (8).withHeight (32), round_ (22), juce::Colours::white, Justification::centredLeft); g.setColour (sp::steel); g.setFont (sans (15)); g.drawFittedText (q.summary, r.reduced (18, 0).withTrimmedTop (40).withHeight (40).toNearestInt(), Justification::topLeft, 2, .8f);
        const auto l = list(); for (int i = 0; i < fit() && top_ + i < (int) l.size(); ++i) { const auto& w = l[(size_t) (top_ + i)]; const auto& m = q.mods[(size_t) w.mod]; RF b (r.getX() + 12, r.getY() + H0 + RH * (float) i, r.getWidth() - 36, RH - 2); if (w.kind == 0) { g.setColour (sp::pink.withAlpha (.9f)); g.fillRoundedRectangle (b, 6); text (g, m.target, b.reduced (10, 0), round_ (18), Colour (0xff1d0610), Justification::centredLeft); text (g, (m.saved != juce::File() ? "Saved: " : "") + m.name, b.reduced (10, 0).withTrimmedLeft (150), sans (15), Colour (0xff1d0610), Justification::centredRight); continue; } if (w.kind == 2) { String s; if (! m.est.isEmpty()) s << "Estimated: " << m.est.joinIntoString (", ") << ". "; if (! m.left.isEmpty()) s << "Not carried over: " << m.left.joinIntoString (", ") << "."; g.setColour (sp::blush); g.setFont (sans (14)); g.drawFittedText (s, b.reduced (10, 0).toNearestInt(), Justification::centredLeft, 2, .75f); continue; }
            const auto& v = m.values[(size_t) w.val]; const auto* pr = Snap::target (m.target)->find (v.id); g.setColour (Colour (0xff26262b)); g.fillRoundedRectangle (b, 5); text (g, pr->name, b.reduced (10, 0), sans (16), sp::steel, Justification::centredLeft); text (g, Snap::shown (*pr, v.v), b.reduced (10, 0), sans (16), juce::Colours::white, Justification::centredRight); }
        if ((int) l.size() > fit()) { const float h = (float) fit() * RH, n = (float) l.size(); g.setColour (sp::pink); g.fillRoundedRectangle (r.getRight() - 16, r.getY() + H0 + h * (float) top_ / n, 6, h * (float) fit() / n, 3); }
    }
    void clicked()
    {
        const auto l = list(); const int i = top_ + (int) std::floor (((float) rows->getMouseXYRelative().y - H0) / RH); if (rows->getMouseXYRelative().y < (int) H0 || i >= (int) l.size()) return; const auto w = l[(size_t) i]; auto& m = p.result.mods[(size_t) w.mod]; const int ver = p.version; if (w.kind == 0) { ask ("Rename preset", "Name for the " + m.target + " preset:", m.name, [this, w, ver] (String s) { if (ver == p.version && s.trim().isNotEmpty()) p.result.mods[(size_t) w.mod].name = s.trim().substring (0, 80); }); return; } if (w.kind != 1) return;
        const auto* pr = Snap::target (m.target)->find (m.values[(size_t) w.val].id); const String range = pr->sw ? "On or Off" : ! pr->choices.isEmpty() ? pr->choices.joinIntoString (", ") : Snap::shown (*pr, pr->lo) + " to " + Snap::shown (*pr, pr->hi); ask (pr->name, range, Snap::shown (*pr, m.values[(size_t) w.val].v), [this, w, pr, ver] (String s) { float v = 0; if (ver != p.version) return; if (Snap::typed (*pr, s, v)) p.result.mods[(size_t) w.mod].values[(size_t) w.val].v = v; else toast.show ("I didn't understand that value, so I left it as it was."); });
    }
    void skin (Graphics& g) override { sp::panel (g, { 16, 64, 462, 590 }, false, 61); sp::panel (g, { 486, 64, 618, 590 }, true, 62); text (g, "No key? Use the Claude app instead:", { 36, 550, 420, 30 }, sans (16), sp::salt, Justification::centredLeft); sp::drift (g, 18, 652, 120, 16, false, -1, 3); sp::drift (g, 1102, 652, 180, 18, true, 1, 4); }
    SnapPlugin& p; Pad *drop, *rows; bool over = false; int top_ = 0; float t = 0; std::unique_ptr<juce::FileChooser> fc;
};
juce::AudioProcessorEditor* SnapPlugin::createEditor() { return new Ed (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SnapPlugin(); }
#if TEST_VynoSnap
#include <iostream>
void snapPaste (SuiteProcessor& p, const String& t, const juce::Image& i) { auto& s = dynamic_cast<SnapPlugin&> (p); s.picture = i; s.paste (t); }
int snapSave (SuiteProcessor& p) { return dynamic_cast<SnapPlugin&> (p).saveAll(); }
#endif
