#pragma once
// The part every Vyno.ai plugin carries: it shows itself to the Mix Assistant and carries out what the assistant sends.
#include "Link.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace vyno
{
struct LinkHost
{
    virtual ~LinkHost() = default;
    virtual uint32_t linkCaps() const = 0;                              // bit per Setting
    virtual float linkGet (int setting) const = 0;
    virtual void linkSet (uint32_t mask, const Settings&) = 0;
    virtual int linkTune() const { return 0; }
    virtual void linkAuto (int /*style*/, float /*lufs*/) {}            // run the plugin's own Vyno.ai
    virtual std::vector<float> linkSave() const = 0;
    virtual void linkLoad (const std::vector<float>&) = 0;
    virtual int linkRole() const = 0;                                   // best guess when nobody has chosen
};

class LinkClient
{
public:
    LinkClient() { do id = (uint64_t) juce::Random::getSystemRandom().nextInt64(); while (id == 0); loud.prepare (48000); }
    ~LinkClient() { if (auto* s = slot.load()) if (s->owner == id) s->owner = 0; }

    std::atomic<bool> compare { false };        // play untouched while the assistant shows "Before"
    int chosenRole = -1; juce::int64 lastUpdate = 0;
    bool linked() const { return slot.load() != nullptr; }
    void setTrackName (const juce::String& n) { const juce::ScopedLock l (lock); pending = n; }   // any thread
    juce::String trackName() const { const juce::ScopedLock l (lock); return pending; }
    int role (const LinkHost& h) const { if (chosenRole >= 0) return chosenRole; const auto n = trackName(); const int g = n.isEmpty() ? (int) Other : guessRole (n); return g != Other ? g : h.linkRole(); }

    void prepare (double fs) { loud.prepare (fs); tap.prepare (fs); }
    void audio (const float* const* x, int channels, int n, juce::AudioPlayHead* ph)
    {
        if (wantReset.exchange (false)) loud.reset();
        if (compare) return;
        loud.process (x, channels, n);
        auto* s = slot.load(); if (s == nullptr || s->role != Lead || ph == nullptr) return;
        if (const auto p = ph->getPosition()) if (p->getIsPlaying()) if (const auto t = p->getTimeInSamples()) tap.write (x, channels, n, *t, s->tap, s->tapStart, s->tapEnd);
    }
    void tick (LinkHost& h, const juce::String& plugin)     // about ten times a second, message thread
    {
        auto* sh = link->get(); if (sh == nullptr) return;
        auto* s = slot.load();
        if (s == nullptr || s->owner != id) { slot = nullptr; s = link->claim (id); if (s == nullptr) return; seenReset = sh->resetSeq; slot = s; }
        s->beat = nowMs();
        if (s->cmdSeq != s->ackSeq)
        {
            const auto seq = s->cmdSeq.load(); const auto batch = s->batch.load(); const int op = s->cmdOp;
            if (op == opSet || op == opAuto) { if (history.empty() || history.back().first != batch) { history.push_back ({ batch, h.linkSave() }); if (history.size() > 20) history.erase (history.begin()); } }
            if (op == opSet)
            {
                Settings v = neutral(); uint32_t m = s->cmdMask & h.linkCaps();
                for (int i = 0; i < numSettings; ++i) { const float x = s->cmd[i]; if (std::isfinite (x)) v[(size_t) i] = juce::jlimit (ranges()[(size_t) i].lo, ranges()[(size_t) i].hi, x); else m &= ~(1u << i); }
                if (m) h.linkSet (m, v);
            }
            else if (op == opAuto) { h.linkAuto (s->cmdArg, s->cmdLufs); autoRan = true; }
            else if (op == opUndo) { for (size_t i = history.size(); i-- > 0;) if (history[i].first == batch) { h.linkLoad (history[i].second); history.resize (i); break; } }
            else if (op == opRole) chosenRole = juce::jlimit (-1, (int) Other, (int) s->cmdArg);
            if (op != opRole) lastUpdate = nowMs();
            publish (*s, h, plugin); s->ackSeq = seq;
        }
        publish (*s, h, plugin);
        if (seenReset != sh->resetSeq) { seenReset = sh->resetSeq; wantReset = true; }
        s->lufs = loud.integrated.load(); s->momentary = loud.momentary.load(); compare = nowMs() < sh->compareUntil;
    }
private:
    void publish (Slot& s, LinkHost& h, const juce::String& plugin)
    {
        const auto n = trackName(); s.role = role (h); s.named = n.isNotEmpty(); Link::write (s.name, n.isNotEmpty() ? n : plugin); Link::write (s.plugin, plugin);
        s.caps = h.linkCaps(); const int t = h.linkTune(); s.tune = t == 1 && autoRan ? 2 : t; for (int i = 0; i < numSettings; ++i) s.now[i] = h.linkGet (i);
    }
    juce::SharedResourcePointer<Link> link; std::atomic<Slot*> slot { nullptr }; uint64_t id = 0; Loudness loud; Tap tap; std::atomic<bool> wantReset { false }; uint32_t seenReset = 0; bool autoRan = false;
    std::vector<std::pair<uint32_t, std::vector<float>>> history; juce::CriticalSection lock; juce::String pending;
};
} // namespace vyno
