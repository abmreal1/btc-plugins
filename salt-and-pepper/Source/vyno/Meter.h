#pragma once
// Loudness (ITU-R BS.1770 / EBU R128), tonal balance, width and vocal-in-mix measurement.
#include "Dsp.h"
#include <atomic>
#include <cstdint>
#include <juce_dsp/juce_dsp.h>

namespace vyno
{
class Loudness
{
public:
    std::atomic<float> integrated { -100 }, shortTerm { -100 }, momentary { -100 }, range { 0 }, seconds { 0 };

    void prepare (double sampleRate)
    {
        fs = sampleRate; hop = (int) std::lround (fs * 0.1);
        double K = std::tan (kPi * 1681.974450955533 / fs), Q = 0.7071752369554196, Vh = std::pow (10.0, 3.999843853973347 / 20), Vb = std::pow (Vh, 0.4996667741545416);
        shelf.set (Vh + Vb * K / Q + K * K, 2 * (K * K - Vh), Vh - Vb * K / Q + K * K, 1 + K / Q + K * K, 2 * (K * K - 1), 1 - K / Q + K * K);
        K = std::tan (kPi * 38.13547087602444 / fs); Q = 0.5003270373238773; const double a0 = 1 + K / Q + K * K;
        hp.set (1, -2, 1, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0);
        reset();
    }
    void reset()
    {
        shelf.reset(); hp.reset(); acc = 0; count = 0; filled = 0; idx = 0; gated = 0;
        ring.fill (0); hist.fill (0); energy.fill (0); shortHist.fill (0);
        integrated = shortTerm = momentary = -100; range = 0; seconds = 0;
    }
    void process (const float* const* x, int channels, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < std::min (channels, 2); ++c) { const float y = hp.process (c, shelf.process (c, x[c][i])); acc += (double) y * y; }
            if (++count == hop) { block (acc / hop * (channels < 2 ? 2.0 : 1.0)); acc = 0; count = 0; }
        }
    }
private:
    static constexpr int bins = 800;            // 0.1 LU steps from -70
    double fs = 48000, acc = 0; int hop = 4800, count = 0, filled = 0, idx = 0, gated = 0;
    Biquad shelf, hp; std::array<double, 30> ring {}; std::array<uint32_t, bins> hist {}, shortHist {}; std::array<double, bins> energy {};
    static float lufs (double e) { return e > 1e-12 ? (float) (-0.691 + 10 * std::log10 (e)) : -100.0f; }
    double mean (int blocks) const { double s = 0; for (int i = 0; i < blocks; ++i) s += ring[(size_t) ((idx + 30 - 1 - i) % 30)]; return s / blocks; }

    void block (double e)
    {
        ring[(size_t) idx] = e; idx = (idx + 1) % 30; filled = std::min (30, filled + 1);
        if (filled < 4) return;
        const double m = mean (4); const float lm = lufs (m); momentary = lm;
        if (lm > -70) { const auto b = (size_t) std::min (bins - 1, (int) ((lm + 70) * 10)); ++hist[b]; energy[b] += m; ++gated; seconds = (float) gated * 0.1f; }
        if (filled == 30)
        {
            const float ls = lufs (mean (30)); shortTerm = ls;
            if (ls > -70) ++shortHist[(size_t) std::min (bins - 1, (int) ((ls + 70) * 10))];
        }
        double s = 0; uint64_t c = 0; for (size_t i = 0; i < bins; ++i) { s += energy[i]; c += hist[i]; }
        if (c == 0) return;
        const float gate = lufs (s / (double) c) - 10; const auto from = (size_t) std::max (0, (int) std::ceil ((gate + 70) * 10));
        s = 0; c = 0; for (size_t i = from; i < bins; ++i) { s += energy[i]; c += hist[i]; }
        if (c) integrated = lufs (s / (double) c);
        uint64_t total = 0; const auto rf = (size_t) std::max (0, (int) ((integrated.load() - 20 + 70) * 10));
        for (size_t i = rf; i < bins; ++i) total += shortHist[i];
        if (total > 10)
        {
            uint64_t run = 0; size_t lo = rf, hi = rf; bool gotLo = false;
            for (size_t i = rf; i < bins; ++i) { run += shortHist[i]; if (! gotLo && run >= total / 10) { lo = i; gotLo = true; } if (run >= total * 95 / 100) { hi = i; break; } }
            range = (float) (hi - lo) * 0.1f;
        }
    }
};

constexpr int numBands = 28;      // third octaves, 31.5 Hz to 16 kHz
inline float bandHz (int i) { return 1000.0f * std::pow (2.0f, (float) (i - 15) / 3.0f); }

class Balance
{
public:
    std::array<std::atomic<float>, numBands> bands {};   // dB
    std::atomic<float> width { 0 }, correlation { 0 }, peakDb { -100 };
    std::atomic<int> frames { 0 };

    void prepare (double sampleRate)
    {
        fs = sampleRate; order = fs > 60000 ? 14 : 13; size = 1 << order;
        fft = std::make_unique<juce::dsp::FFT> (order);
        window.resize ((size_t) size); for (int i = 0; i < size; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2 * kPi * i / size));
        fifo.assign ((size_t) size, 0); work.assign ((size_t) size * 2, 0); reset();
    }
    void reset()
    {
        fill = 0; sum.fill (0); mm = ss = ll = rr = lr = 0; frames = 0; top = 0; width = correlation = 0; peakDb = -100;
        for (auto& b : bands) b = -100; for (auto& p : tp) p.reset();
    }
    void process (const float* const* x, int channels, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = x[0][i], r = channels > 1 ? x[1][i] : l, m = 0.5f * (l + r), s = 0.5f * (l - r);
            top = std::max (top, std::max (tp[0].push (l), channels > 1 ? tp[1].push (r) : 0.0f));
            fm += m * m; fs2 += s * s; fl += l * l; fr += r * r; flr += l * r;
            fifo[(size_t) fill] = m;           
            if (++fill == size) frame();
        }
    }
private:
    double fs = 48000, mm = 0, ss = 0, ll = 0, rr = 0, lr = 0, fm = 0, fs2 = 0, fl = 0, fr = 0, flr = 0;
    int order = 13, size = 8192, fill = 0; float top = 0;
    std::unique_ptr<juce::dsp::FFT> fft; std::vector<float> window, fifo, work; std::array<double, numBands> sum {}; PeakInterp tp[2];

    void frame()
    {
        fill = 0;
        const bool loud = (fm + fs2) / size > 1.0e-6;       // skip gaps
        if (loud)
        {
            mm += fm; ss += fs2; ll += fl; rr += fr; lr += flr;
            for (int i = 0; i < size; ++i) work[(size_t) i] = fifo[(size_t) i] * window[(size_t) i];
            std::fill (work.begin() + size, work.end(), 0.0f);
            fft->performFrequencyOnlyForwardTransform (work.data(), true);
            const double binHz = fs / size;
            for (int b = 0; b < numBands; ++b)
            {
                const double f = bandHz (b), lo = f * std::pow (2.0, -1.0 / 6) / binHz, hi = std::min (size / 2.0 - 1, f * std::pow (2.0, 1.0 / 6) / binHz);
                double e = 0;                                  // whole and partial bins
                for (int k = (int) std::floor (lo); k <= (int) std::floor (hi); ++k)
                    e += (double) work[(size_t) k] * work[(size_t) k] * std::max (0.0, std::min (hi, k + 1.0) - std::max (lo, (double) k));
                sum[(size_t) b] += e;
            }
            const int f = ++frames;
            for (size_t b = 0; b < numBands; ++b) bands[b] = (float) (10 * std::log10 (sum[b] / f + 1e-12));
            width = (float) std::min (100.0, 200.0 * std::sqrt (ss / (mm + 1e-12)));
            correlation = (float) (lr / std::sqrt (ll * rr + 1e-20));
        }
        if (top > 0) peakDb = std::max (peakDb.load(), gainToDb (top));
        top = 0; fm = fs2 = fl = fr = flr = 0;
    }
};

// Keeps a low-rate copy of a signal, addressed by song position, so the assistant can find
// how loud a track really is in the mix. Plugins sit before the DAW fader; this sees past it.
constexpr int kTapSize = 32768, kDecim = 8;
class Tap
{
public:
    void prepare (double fs) { hp.pass (fs, 200, 0.707, true); lp1.pass (fs, 1200, 0.54, false); lp2.pass (fs, 1200, 1.31, false); next = -1; }
    template <typename Ring> void write (const float* const* x, int channels, int n, int64_t songPos, Ring& ring, std::atomic<int64_t>& start, std::atomic<int64_t>& end)
    {
        if (songPos != next) { hp.reset(); lp1.reset(); lp2.reset(); start = (songPos + kDecim - 1) / kDecim + 64; end = start.load(); }
        for (int i = 0; i < n; ++i)
        {
            const float m = channels > 1 ? 0.5f * (x[0][i] + x[1][i]) : x[0][i], y = lp2.process (0, lp1.process (0, hp.process (0, m)));
            const int64_t t = songPos + i;
            if (t >= 0 && t % kDecim == 0) ring[(size_t) ((t / kDecim) & (kTapSize - 1))].store (y, std::memory_order_relaxed);
        }
        next = songPos + n; if (next / kDecim > start) end = next / kDecim;
    }
private:
    Biquad hp, lp1, lp2; int64_t next = -1;
};

// Least-squares gain of `track` inside `mix`, searching for the delay between them. False if it can't be heard clearly.
template <typename A, typename B>
bool gainInMix (const A& mix, const B& track, int64_t start, int64_t end, float& gainDb)
{
    constexpr int len = 12288, lag = 200;
    if (end - start < len + 2 * lag) return false;
    static thread_local std::vector<float> m, t; m.resize (len); t.resize (len + 2 * lag);
    const int64_t from = end - len - lag; double tt = 0, mm = 0;
    for (int i = 0; i < len; ++i) { m[(size_t) i] = mix[(size_t) ((from + i) & (kTapSize - 1))].load (std::memory_order_relaxed); mm += (double) m[(size_t) i] * m[(size_t) i]; }
    for (int i = 0; i < len + 2 * lag; ++i) t[(size_t) i] = track[(size_t) ((from - lag + i) & (kTapSize - 1))].load (std::memory_order_relaxed);
    for (int i = 0; i < len; ++i) tt += (double) t[(size_t) (i + lag)] * t[(size_t) (i + lag)];
    if (tt / len < 1e-8 || mm / len < 1e-10) return false;
    float best = 0;
    for (int d = 0; d <= 2 * lag; ++d)
    {
        float s = 0; const float *a = m.data(), *b = t.data() + d;
        float part[8] {}; for (int i = 0; i < len; i += 8) for (int k = 0; k < 8; ++k) part[k] += a[i + k] * b[i + k];
        for (float p : part) s += p;
        best = std::max (best, s);
    }
    if (best / std::sqrt (tt * mm) < 0.15) return false;
    gainDb = (float) (20 * std::log10 (best / tt)); return true;
}
} // namespace vyno
