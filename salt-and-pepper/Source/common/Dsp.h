#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <array>
#include <cmath>
#include <complex>

namespace shx
{
using juce::jlimit; using juce::jmax; using juce::jmin; using juce::String;
constexpr double kPi = 3.14159265358979323846;

inline float db2lin (float d) noexcept { return std::exp (d * 0.11512925464970229f); }
inline float lin2db (float g) noexcept { return 8.685889638065037f * std::log (jmax (g, 1.0e-7f)); }
inline float coefMs (double ms, double sr) noexcept { return ms <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (ms * 0.001 * sr)); }
inline float hz2note (float hz, float ref = 440.0f) noexcept { return 69.0f + 12.0f * std::log2 (hz / ref); }
inline float softClip (float x) noexcept { return std::tanh (x); }

//==============================================================================
/** Topology-preserving state variable filter; stays stable while its gain is being modulated. */
struct SvfCoef
{
    enum Type { Bell, LowShelf, HighShelf, HighPass, LowPass, BandPass };
    double g = 0.1, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;

    static double warp (double f, double sr) noexcept { return std::tan (kPi * jlimit (5.0, sr * 0.49, f) / sr); }

    void set (Type t, double warped, double q, double dB) noexcept
    {
        const double A = std::exp (dB * 0.05756462732485115);
        g = warped; k = 1.0 / q;
        switch (t)
        {
            case Bell:      k = 1.0 / (q * A); m0 = 1; m1 = k * (A * A - 1); m2 = 0; break;
            case LowShelf:  g /= std::sqrt (A); m0 = 1; m1 = k * (A - 1); m2 = A * A - 1; break;
            case HighShelf: g *= std::sqrt (A); m0 = A * A; m1 = k * (1 - A) * A; m2 = 1 - A * A; break;
            case HighPass:  m0 = 1; m1 = -k; m2 = -1; break;
            case LowPass:   m0 = 0; m1 = 0; m2 = 1; break;
            case BandPass:  m0 = 0; m1 = k; m2 = 0; break;
        }
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    double magnitude (double f, double sr) const noexcept
    {
        const std::complex<double> s (0.0, std::tan (kPi * jmin (f, sr * 0.4999) / sr) / g);
        return std::abs (m0 + (m1 * s + m2) / (s * s + k * s + 1.0));
    }
};
struct SvfState
{
    double z1 = 0, z2 = 0;
    inline double tick (const SvfCoef& c, double x) noexcept
    {
        const double v3 = x - z2, v1 = c.a1 * z1 + c.a2 * v3, v2 = z2 + c.a2 * z1 + c.a3 * v3;
        z1 = 2 * v1 - z1; z2 = 2 * v2 - z2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
    void reset() noexcept { z1 = z2 = 0; }
};
/** Coefficient + two channels of state. */
struct Svf2
{
    SvfCoef c; SvfState s[2];
    void set (SvfCoef::Type t, double f, double q, double dB, double sr) noexcept { c.set (t, SvfCoef::warp (f, sr), q, dB); }
    float tick (int ch, float x) noexcept { return (float) s[ch].tick (c, x); }
    void reset() noexcept { s[0].reset(); s[1].reset(); }
};

//==============================================================================
/** Gain-reduction ballistics in dB with optional auto release (fast after transients, slow under sustained reduction). */
struct Ballistics
{
    float env = 0, avg = 0;
    inline float tick (float target, float att, float rel, float relFast, float avgC, bool arc) noexcept
    {
        // env and target are "amount of gain change" (>= 0)
        if (target > env) env = target + (env - target) * att;
        else
        {
            const float r = arc ? (env > avg * 1.15f ? relFast : rel) : rel;
            env = target + (env - target) * r;
        }
        avg = env + (avg - env) * avgC;
        return env;
    }
    void reset() noexcept { env = avg = 0; }
};

/** Soft-knee compressor curve: returns dB of gain change (negative = down) for ratio >= 1, positive "expansion" when ratio < 1. */
inline float compCurve (float levelDb, float thr, float ratio, float knee) noexcept
{
    const float over = levelDb - thr, slope = 1.0f / ratio - 1.0f;
    if (2 * over < -knee) return 0;
    if (2 * std::abs (over) <= knee && knee > 0) { const float t = over + knee * 0.5f; return slope * t * t / (2 * knee); }
    return slope * over;
}

//==============================================================================
/** Linkwitz-Riley 4th order splitter, two channels. */
struct LR4
{
    SvfCoef lp, hp; SvfState l[2][2], h[2][2];
    void set (double f, double sr) noexcept { const auto w = SvfCoef::warp (f, sr); lp.set (SvfCoef::LowPass, w, 0.70710678, 0); hp.set (SvfCoef::HighPass, w, 0.70710678, 0); }
    void split (int ch, float x, float& lo, float& hi) noexcept
    {
        lo = (float) l[ch][1].tick (lp, l[ch][0].tick (lp, x));
        hi = (float) h[ch][1].tick (hp, h[ch][0].tick (hp, x));
    }
    float allpass (int ch, float x) noexcept { float a, b; split (ch, x, a, b); return a + b; }
};

//==============================================================================
/** ITU-R BS.1770 loudness: momentary, short-term and gated integrated. */
class Loudness
{
public:
    void prepare (double sr)
    {
        shelf.set (SvfCoef::HighShelf, 1499.0, 0.7071752, 3.99984, sr); // pole lands on the 1681.97 Hz of the standard's pre-filter
        hp.set (SvfCoef::HighPass, 38.1355, 0.5003270, 0, sr);
        hop = (int) (sr * 0.1); reset();
    }
    void reset() { shelf.reset(); hp.reset(); sum = 0; n = 0; hops = 0; blocks.clear(); momentary = shortTerm = integrated = -70.0f; ring.fill (0); pos = 0; }
    void push (const float* l, const float* r, int num)
    {
        for (int i = 0; i < num; ++i)
        {
            const float a = 1.005f * hp.tick (0, shelf.tick (0, l[i])), b = r ? 1.005f * hp.tick (1, shelf.tick (1, r[i])) : a;
            sum += (double) a * a + (double) b * b;
            if (++n >= hop) { ring[(size_t) pos] = sum / hop; pos = (pos + 1) % 30; sum = 0; n = 0; update(); }
        }
    }
    std::atomic<float> momentary { -70 }, shortTerm { -70 }, integrated { -70 };
private:
    static float toLufs (double p) { return p <= 1e-9 ? -70.0f : (float) (-0.691 + 10 * std::log10 (p)); }
    void update()
    {
        double m = 0, s = 0; for (int i = 0; i < 30; ++i) { const double v = ring[(size_t) ((pos - 1 - i + 60) % 30)]; if (i < 4) m += v; s += v; }
        m /= 4; s /= 30; momentary = toLufs (m); shortTerm = toLufs (s);
        if (hops < 4) ++hops; if (hops == 4 && toLufs (m) > -70.0f) { const int b = jlimit (0, 699, (int) ((toLufs (m) + 70.0f) * 10.0f)); if (blocks.empty()) { blocks.assign (700, 0); energy.assign (700, 0.0); } blocks[(size_t) b]++; energy[(size_t) b] += m; }
        if (blocks.empty()) return;
        double e = 0; juce::int64 c = 0; for (size_t i = 0; i < 700; ++i) { e += energy[i]; c += blocks[i]; }
        if (c == 0) return;
        const int gate = jlimit (0, 699, (int) ((toLufs (e / (double) c) - 10.0f + 70.0f) * 10.0f));
        e = 0; c = 0; for (size_t i = (size_t) gate; i < 700; ++i) { e += energy[i]; c += blocks[i]; }
        if (c > 0) integrated = toLufs (e / (double) c);
    }
    Svf2 shelf, hp; int hop = 4800, n = 0, pos = 0, hops = 0; double sum = 0; std::array<double, 30> ring {}; std::vector<juce::int64> blocks; std::vector<double> energy;
};

//==============================================================================
/** Look-ahead limiter with inter-sample peak detection. */
class Limiter
{
public:
    void prepare (double sampleRate, double lookMs)
    {
        sr = sampleRate; look = jmax (8, (int) (lookMs * 0.001 * sr)); size = look + 1;
        for (auto& d : delay) d.assign ((size_t) (look + 16), 0.0f);
        minBuf.assign ((size_t) size, 1.0f); minIdx.assign ((size_t) size, 0); box.assign ((size_t) look, 1.0f);
        // 4x polyphase interpolator, 12 taps per phase
        for (int p = 0; p < 4; ++p) { double s = 0; for (int t = 0; t < 12; ++t) { const double x = t - 5.5 + (0.5 - (p + 0.5) / 4.0); const double w = 0.5 + 0.5 * std::cos (kPi * x / 6.5); fir[p][t] = (float) ((std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * w); s += fir[p][t]; } for (auto& v : fir[p]) v /= (float) s; }
        reset();
    }
    void reset() { for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f); std::fill (box.begin(), box.end(), 1.0f); boxSum = look; head = tail = 0; count = 0; w = 0; bi = 0; rel = 1; for (auto& h : hist) h.fill (0); gr = 1; }
    int latency() const { return look + 6; }
    float gr = 1;
    void process (float* const* ch, int nch, int num, float ceiling, float releaseMs)
    {
        const float rc = coefMs (releaseMs, sr), rcFast = coefMs (releaseMs * 0.15, sr);
        const int dl = (int) delay[0].size(); float worst = 1;
        for (int i = 0; i < num; ++i)
        {
            float pk = 0;
            for (int c = 0; c < nch; ++c)
            {
                auto& h = hist[(size_t) c]; for (int t = 11; t > 0; --t) h[(size_t) t] = h[(size_t) t - 1]; h[0] = ch[c][i];
                pk = jmax (pk, std::abs (h[0]));
                for (auto& f : fir) { float s = 0; for (int t = 0; t < 12; ++t) s += f[t] * h[(size_t) t]; pk = jmax (pk, std::abs (s)); }
            }
            const float want = pk > ceiling ? ceiling / pk : 1.0f;
            // sliding minimum over the look-ahead window
            while (tail != head && minBuf[(size_t) ((tail + size - 1) % size)] >= want) tail = (tail + size - 1) % size;
            minBuf[(size_t) tail] = want; minIdx[(size_t) tail] = count; tail = (tail + 1) % size;
            while (minIdx[(size_t) head] <= count - look) head = (head + 1) % size;
            ++count;
            const float m = minBuf[(size_t) head];
            rel = m < rel ? m : m + (rel - m) * (rel < 0.6f ? rcFast : rc);
            boxSum += rel - box[(size_t) bi]; box[(size_t) bi] = rel; if (++bi >= look) { bi = 0; boxSum = 0; for (auto v : box) boxSum += v; }
            const float g = (float) (boxSum / look); worst = jmin (worst, g);
            for (int c = 0; c < nch; ++c)
            {
                auto& d = delay[(size_t) c]; d[(size_t) w] = ch[c][i];
                int rd = w - (look + 6 - 1) - 1; while (rd < 0) rd += dl;
                ch[c][i] = jlimit (-ceiling, ceiling, d[(size_t) rd] * g);
            }
            if (++w >= dl) w = 0;
        }
        gr = worst;
    }
private:
    double sr = 48000; int look = 100, size = 101, head = 0, tail = 0, w = 0, bi = 0; juce::int64 count = 0; float rel = 1; double boxSum = 1;
    std::array<std::vector<float>, 2> delay; std::vector<float> minBuf, box; std::vector<juce::int64> minIdx; std::array<std::array<float, 12>, 2> hist {}; float fir[4][12] {};
};

//==============================================================================
/** Lock-free audio -> UI spectrum feed. */
class Scope
{
public:
    static constexpr int order = 12, N = 1 << order;
    void push (const float* l, const float* r, int n) noexcept
    {
        int a, b, c, d; fifo.prepareToWrite (jmin (n, fifo.getFreeSpace()), a, b, c, d);
        for (int i = 0; i < b; ++i) buf[(size_t) (a + i)] = r ? 0.5f * (l[i] + r[i]) : l[i];
        for (int i = 0; i < d; ++i) buf[(size_t) (c + i)] = r ? 0.5f * (l[b + i] + r[b + i]) : l[b + i];
        fifo.finishedWrite (b + d);
    }
    /** Pulls everything available; fn is called with a Hann-windowed magnitude spectrum (N/2 bins, full-scale sine = 1) per hop. */
    template <typename F> void pull (F&& fn)
    {
        // only what was queued on entry: an offline render refills the queue faster than the UI can drain it
        for (int todo = fifo.getNumReady() / (N / 4); todo > 0; --todo)
        {
            std::memmove (hist.data(), hist.data() + N / 4, sizeof (float) * (size_t) (N * 3 / 4));
            int a, b, c, d; fifo.prepareToRead (N / 4, a, b, c, d);
            std::copy_n (buf.data() + a, b, hist.data() + N * 3 / 4); std::copy_n (buf.data() + c, d, hist.data() + N * 3 / 4 + b);
            fifo.finishedRead (b + d);
            for (int i = 0; i < N; ++i) work[(size_t) i] = hist[(size_t) i] * (0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) N));
            std::fill (work.begin() + N, work.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (work.data());
            for (int i = 0; i < N / 2; ++i) work[(size_t) i] *= 4.0f / (float) N;
            fn (work.data(), hist.data());
        }
    }
private:
    juce::dsp::FFT fft { order }; juce::AbstractFifo fifo { 1 << 16 };
    std::vector<float> buf = std::vector<float> (1 << 16), hist = std::vector<float> ((size_t) N), work = std::vector<float> ((size_t) N * 2);
};
} // namespace shx
