#pragma once
// How the two plugins talk: a small shared-memory file on this computer. Nothing goes over a network.
#include "Meter.h"
#include <juce_core/juce_core.h>

namespace vyno
{
enum Role { Kick, Bass, Snare, Hats, Lead, Backing, Melody, Beat, Effects, Other, numRoles };
inline const char* roleName (int r) { static const char* n[] { "Kick", "808 / Bass", "Snare", "Hats", "Lead vocal", "Ad-libs", "Melody", "Beat", "Effects", "Other" }; return n[juce::jlimit (0, (int) Other, r)]; }

inline int guessRole (const juce::String& trackName)
{
    const auto n = trackName.toLowerCase();
    auto has = [&] (std::initializer_list<const char*> words) { for (auto* w : words) if (n.contains (w)) return true; return false; };
    if (has ({ "ad lib", "adlib", "ad-lib", "back", "bgv", "bg v", "harmon", "double", "dub", "choir", "stack" })) return Backing;
    if (has ({ "vocal", "vox", "voice", "lead v", "verse", "hook", "rap", "sing" })) return Lead;
    if (has ({ "kick", "bd", "bass drum" })) return Kick;
    if (has ({ "808", "bass", "sub" })) return Bass;
    if (has ({ "snare", "clap", "rim" })) return Snare;
    if (has ({ "hat", "hh", "cymbal", "ride", "crash", "shaker", "perc" })) return Hats;
    if (has ({ "beat", "instrumental", "2 track", "2track" })) return Beat;
    if (has ({ "fx", "reverb", "delay", "echo", "send", "return", "verb" })) return Effects;
    if (has ({ "melod", "synth", "piano", "keys", "guitar", "pad", "sample", "lead", "string", "organ", "pluck" })) return Melody;
    return Other;
}

constexpr int kSlots = 32;
enum Op { opSet, opUndo, opAuto, opRole };
struct Slot
{
    std::atomic<uint64_t> owner; std::atomic<int64_t> beat; std::atomic<int32_t> role, tune, named;   // tune: 0 never, 1 still at its default settings, 2 already set up
    std::atomic<uint32_t> caps; char name[96], plugin[64];                                            // caps: which Settings this plugin can carry out
    std::atomic<float> lufs, momentary; std::atomic<float> now[numSettings];
    std::atomic<uint32_t> cmdSeq, ackSeq, cmdMask, batch; std::atomic<int32_t> cmdOp, cmdArg; std::atomic<float> cmdLufs, cmd[numSettings];
    std::atomic<int64_t> tapStart, tapEnd; std::atomic<float> tap[kTapSize];
};
struct Shared
{
    std::atomic<int64_t> compareUntil;      // tracks play untouched until this time; the assistant keeps renewing it
    std::atomic<uint32_t> resetSeq;         // bumped to make every plugin measure from scratch
    Slot slots[kSlots];
};
static_assert (std::atomic<float>::is_always_lock_free && std::atomic<int64_t>::is_always_lock_free, "shared memory needs lock-free atomics");
inline int64_t nowMs() { return juce::Time::currentTimeMillis(); }

class Link
{
public:
    Link()
    {
        juce::InterProcessLock lock ("VynoMixAssistantLink2"); const juce::InterProcessLock::ScopedLockType sl (lock);
       #if JUCE_MAC
        juce::File dir ("/Users/Shared/Vyno");
       #else
        auto dir = juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory).getChildFile ("Vyno");
       #endif
        for (auto d : { dir, juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Vyno") })
        {
            d.createDirectory(); auto f = d.getChildFile ("link-3.bin");
            if (f.getSize() != (juce::int64) sizeof (Shared))
            {
                f.deleteFile(); juce::FileOutputStream out (f);
                if (out.failedToOpen() || ! out.writeRepeatedByte (0, sizeof (Shared))) continue;
                out.flush(); f.setReadOnly (false);
               #if ! JUCE_WINDOWS
                chmodAll (d, f);
               #endif
            }
            map = std::make_unique<juce::MemoryMappedFile> (f, juce::MemoryMappedFile::readWrite);
            if (map->getData() != nullptr && map->getSize() >= sizeof (Shared)) { shared = static_cast<Shared*> (map->getData()); break; }
            map.reset();
        }
    }
    Shared* get() const { return shared; }

    // Track side
    Slot* claim (uint64_t id)
    {
        if (shared == nullptr) return nullptr;
        juce::InterProcessLock lock ("VynoMixAssistantLink2"); const juce::InterProcessLock::ScopedLockType sl (lock);
        for (auto& s : shared->slots)
            if (s.owner == 0 || nowMs() - s.beat > 6000)
            {
                s.beat = nowMs(); s.owner = id; s.role = Other; s.tune = 0; s.named = 0; s.caps = 0; s.cmdSeq = 0; s.ackSeq = 0; s.plugin[0] = 0; s.lufs = -100; s.momentary = -100; s.tapStart = s.tapEnd = 0; s.name[0] = 0;
                for (int i = 0; i < numSettings; ++i) { s.now[i] = neutral()[(size_t) i]; s.cmd[i] = neutral()[(size_t) i]; }
                return &s;
            }
        return nullptr;
    }
    template <size_t N> static void write (char (&to)[N], const juce::String& n) { if (read (to) != n.substring (0, (int) N / 2)) n.substring (0, (int) N / 2).copyToUTF8 (to, N); }
    template <size_t N> static juce::String read (const char (&from)[N])
    {
        char c[N]; std::copy (std::begin (from), std::end (from), c); c[N - 1] = 0;
        return juce::CharPointer_UTF8::isValidString (c, (int) N) ? juce::String::fromUTF8 (c) : juce::String();
    }
private:
   #if ! JUCE_WINDOWS
    static void chmodAll (const juce::File& d, const juce::File& f);
   #endif
    std::unique_ptr<juce::MemoryMappedFile> map; Shared* shared = nullptr;
};
} // namespace vyno

#if ! JUCE_WINDOWS
 #include <sys/stat.h>
inline void vyno::Link::chmodAll (const juce::File& d, const juce::File& f)
{ ::chmod (d.getFullPathName().toRawUTF8(), 0777); ::chmod (f.getFullPathName().toRawUTF8(), 0666); }
#endif
