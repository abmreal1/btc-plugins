#pragma once
// Audio processing shared by both plugins. No JUCE, no allocation after prepare().
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vyno
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToGain (float db)   { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)    { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    float process (int ch, float x)
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    static double omega (double fs, double f) { return 2.0 * kPi * std::min (f, fs * 0.45) / fs; }

    void bell (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = omega (fs, f), al = std::sin (w) / (2 * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf (double fs, double f, double db, bool high)
    {
        const double A = std::pow (10.0, db / 40.0), w = omega (fs, f), c = std::cos (w) * (high ? -1.0 : 1.0);
        const double s = 2 * std::sqrt (A) * std::sin (w) / std::sqrt (2.0), k = high ? -1.0 : 1.0;
        set (A * ((A + 1) - (A - 1) * c + s), k * 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
             (A + 1) + (A - 1) * c + s, k * -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
    }
    void pass (double fs, double f, double q, bool high)
    {
        const double w = omega (fs, f), al = std::sin (w) / (2 * q), c = std::cos (w), m = high ? (1 + c) : (1 - c);
        set (m / 2, high ? -m : m, m / 2, 1 + al, -2 * c, 1 - al);
    }
};

// The nine settings the assistant can send to a track, in this order everywhere.
enum Setting { sLow, sLowHz, sMud, sHigh, sRatio, sDeess, sSat, sWidth, sLevel, numSettings };
using Settings = std::array<float, numSettings>;
inline Settings neutral() { return { 0, 60, 0, 0, 1, 0, 0, 100, 0 }; }
struct Range { const char* id; const char* name; float lo, hi, def; };
inline const std::array<Range, numSettings>& ranges()
{
    static const std::array<Range, numSettings> r { {
        { "low", "Low end", -12, 12, 0 }, { "lowhz", "Low frequency", 30, 150, 60 }, { "mud", "Low mids", -9, 9, 0 },
        { "high", "Highs", -9, 9, 0 }, { "ratio", "Compression", 1, 8, 1 }, { "deess", "De-ess", -12, 0, 0 },
        { "sat", "Warmth", 0, 100, 0 }, { "width", "Stereo width", 0, 200, 100 }, { "level", "Level", -12, 12, 0 } } };
    return r;
}

// EQ, compressor, de-esser, saturation, width and level. Zero latency.
class Chain
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        fs = sampleRate;
        dry[0].assign ((size_t) maxBlock, 0); dry[1].assign ((size_t) maxBlock, 0);
        smooth = 1.0f - std::exp (-(float) step / (float) (fs * 0.03));
        essHp.pass (fs, 5500, 0.707, true);
        reset();
    }
    void reset()
    {
        for (auto* b : { &low, &mud, &high, &essHp }) b->reset();
        level2 = program = 0; gr = 0; makeup = 0; essE = fullE = 1.0e-9f; essG = 1; sideLp = 0; first = true; reduction = 0;
    }
    float reductionDb() const { return reduction; }

    void process (float* const* io, int channels, int n, const Settings& target, bool bypass)
    {
        if (first) { cur = target; wet = bypass ? 0.0f : 1.0f; update (true); first = false; }
        n = std::min (n, (int) dry[0].size());
        const int nc = std::min (channels, 2);
        for (int c = 0; c < nc; ++c) std::copy (io[c], io[c] + n, dry[(size_t) c].begin());

        for (int at = 0; at < n; at += step)
        {
            const int m = std::min (step, n - at);
            for (int i = 0; i < numSettings; ++i) cur[(size_t) i] += smooth * (target[(size_t) i] - cur[(size_t) i]);
            const float wetFrom = wet; wet += smooth * ((bypass ? 0.0f : 1.0f) - wet);
            update (false);
            float* s[2] { io[0] + at, nc > 1 ? io[1] + at : nullptr };
            run (s, nc, m);
            for (int c = 0; c < nc; ++c)
                for (int i = 0; i < m; ++i)
                {
                    const float w = wetFrom + (wet - wetFrom) * (float) i / (float) m, d = dry[(size_t) c][(size_t) (at + i)];
                    const float y = d + w * (s[c][i] - d);
                    s[c][i] = std::isfinite (y) ? y : 0.0f;
                }
        }
        if (! std::isfinite (level2) || ! std::isfinite (low.z1[0])) reset();
    }

private:
    static constexpr int step = 32;
    double fs = 48000; float smooth = 0.1f, wet = 1; bool first = true;
    Settings cur = neutral(), made {};
    Biquad low, mud, high, essHp;
    std::vector<float> dry[2];
    float level2 = 0, program = 0, gr = 0, makeup = 0, essE = 0, fullE = 0, essG = 1, sideLp = 0, reduction = 0;

    void update (bool force)
    {
        auto moved = [&] (int i) { return force || std::abs (cur[(size_t) i] - made[(size_t) i]) > 1.0e-3f; };
        // Shelf corner sits above the named frequency, so the named frequency gets nearly the full move.
        if (moved (sLow) || moved (sLowHz)) { low.shelf (fs, cur[sLowHz] * 2.2, cur[sLow], false); made[sLow] = cur[sLow]; made[sLowHz] = cur[sLowHz]; }
        if (moved (sMud))  { mud.bell (fs, 320, 0.8, cur[sMud]);        made[sMud] = cur[sMud]; }
        if (moved (sHigh)) { high.shelf (fs, 6500, cur[sHigh], true);   made[sHigh] = cur[sHigh]; }
    }
    void run (float* const* s, int nc, int n)
    {
        const float aDet = coef (0.006f), aAtk = coef (0.008f), aRel = coef (0.14f), aProg = coef (1.5f), aEss = coef (0.002f), aEssG = coef (0.004f), aSide = coef (1.0f / (2.0f * (float) kPi * 180.0f));
        const float slope = 1.0f - 1.0f / std::max (1.0f, cur[sRatio]), lvl = dbToGain (cur[sLevel]);
        const float mix = cur[sSat] * 0.01f, drive = 1.0f + 2.0f * mix, wide = cur[sWidth] * 0.01f, essMin = cur[sDeess];
        for (int i = 0; i < n; ++i)
        {
            float x[2] { s[0][i], nc > 1 ? s[1][i] : s[0][i] };
            for (int c = 0; c < nc; ++c) x[c] = high.process (c, mud.process (c, low.process (c, x[c])));
            if (nc < 2) x[1] = x[0];

            // Compressor. The threshold follows the track's own level, so it works at any gain.
            const float p = 0.5f * (x[0] * x[0] + x[1] * x[1]);
            level2 += aDet * (p - level2) + 1.0e-20f;
            if (level2 > 1.0e-6f) program = program <= 0 ? level2 : program + aProg * (level2 - program);
            float want = 0;
            if (slope > 0.001f && program > 0)
            {
                const float over = 10.0f * std::log10 (level2 / program + 1.0e-12f) + 3.0f, knee = 6.0f;
                want = over <= -knee / 2 ? 0.0f : over >= knee / 2 ? over * slope : slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
                want = std::min (want, 18.0f);
            }
            gr += (want > gr ? aAtk : aRel) * (want - gr);
            if (level2 > 1.0e-6f) makeup += aProg * (gr - makeup);
            float g = slope > 0.001f || gr > 0.01f ? dbToGain (makeup - gr) : 1.0f;
            for (float& v : x) v *= g;

            // De-esser: turns down the top band only while it dominates.
            float h[2] { essHp.process (0, x[0]), nc > 1 ? essHp.process (1, x[1]) : 0.0f };
            if (nc < 2) h[1] = h[0];
            essE  += aEss * (0.5f * (h[0] * h[0] + h[1] * h[1]) - essE) + 1.0e-20f;
            fullE += aEss * (0.5f * (x[0] * x[0] + x[1] * x[1]) - fullE) + 1.0e-20f;
            if (essMin < -0.05f)
            {
                const float dominance = 10.0f * std::log10 (essE / fullE) + 9.0f;   // 0 dB here means clearly sibilant
                const float amount = std::min (1.0f, std::max (0.0f, dominance / 6.0f)) * (fullE > 1.0e-7f ? 1.0f : 0.0f);
                essG += aEssG * (dbToGain (essMin * amount) - essG);
            }
            else essG += aEssG * (1.0f - essG);
            for (int c = 0; c < 2; ++c) x[c] += h[c] * (essG - 1.0f);

            if (mix > 0.001f) for (float& v : x) v += mix * (std::tanh (drive * v) / drive - v);

            if (nc > 1)
            {
                const float mid = 0.5f * (x[0] + x[1]), side = 0.5f * (x[0] - x[1]);
                sideLp += aSide * (side - sideLp);
                const float out = side + (wide - 1.0f) * (side - sideLp);   // lows keep their width
                x[0] = mid + out; x[1] = mid - out;
            }
            for (int c = 0; c < nc; ++c) s[c][i] = x[c] * lvl;
        }
        reduction = gr;
    }
    float coef (float seconds) const { return 1.0f - std::exp (-1.0f / (seconds * (float) fs)); }
};

// 4x oversampled peak reading (48-tap windowed sinc).
class PeakInterp
{
public:
    static constexpr int taps = 12, delay = 6;
    PeakInterp()
    {
        for (int p = 0; p < 4; ++p)
        {
            double sum = 0;
            for (int t = 0; t < taps; ++t)
            {
                const double x = t - (taps / 2 - 1) - p * 0.25 , w = 0.5 + 0.5 * std::cos (kPi * x / (taps / 2 + 0.5));
                h[p][t] = (float) ((std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * w); sum += h[p][t];
            }
            for (float& v : h[p]) v /= (float) sum;
        }
        reset();
    }
    void reset() { std::fill (std::begin (buf), std::end (buf), 0.0f); pos = 0; }
    float push (float x)
    {
        buf[pos] = buf[pos + taps] = x; pos = (pos + 1) % taps;
        const float* b = buf + pos; float peak = 0;
        for (auto& ph : h) { float y = 0; for (int t = 0; t < taps; ++t) y += ph[t] * b[t]; peak = std::max (peak, std::abs (y)); }
        return peak;
    }
private:
    float h[4][taps], buf[taps * 2]; int pos = 0;
};

// Lookahead true-peak limiter with a drive stage. Latency is constant, on or off.
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; look = std::max (8, (int) (fs * 0.004)); size = look + PeakInterp::delay;
        for (auto& d : line) d.assign ((size_t) size, 0);
        mins.assign ((size_t) look, 1); avg.assign ((size_t) look, 1); release = 1.0f - std::exp (-1.0f / (0.09f * (float) fs));
        reset();
    }
    void reset()
    {
        for (auto& d : line) std::fill (d.begin(), d.end(), 0.0f);
        std::fill (mins.begin(), mins.end(), 1.0f); std::fill (avg.begin(), avg.end(), 1.0f);
        sum = look; at = w = 0; env = 1; drive = -1; on = -1; for (auto& p : peak) p.reset();
    }
    int latency() const { return size; }
    float reductionDb() const { return red; }
    void process (float* const* io, int channels, int n, float driveDb, float ceilingDb, bool enabled)
    {
        const int nc = std::min (channels, 2); const float ceil = dbToGain (ceilingDb), sm = 1.0f - std::exp (-1.0f / (0.03f * (float) fs));
        const float dT = enabled ? dbToGain (driveDb) : 1.0f, oT = enabled ? 1.0f : 0.0f;
        if (drive < 0) { drive = dT; on = oT; }
        float lowest = 1;
        for (int i = 0; i < n; ++i)
        {
            drive += sm * (dT - drive); on += sm * (oT - on);
            float pk = 0, x[2] {};
            for (int c = 0; c < nc; ++c) { x[c] = io[c][i] * drive; pk = std::max (pk, std::max (std::abs (x[c]), peak[c].push (x[c]))); }
            const float need = pk > ceil ? ceil / pk : 1.0f;
            env = need < env ? need : env + release * (need - env);
            mins[(size_t) w] = env;
            float m = 1; for (float v : mins) m = std::min (m, v);
            sum += m - avg[(size_t) w]; avg[(size_t) w] = m;
            if (++w == look) { w = 0; sum = 0; for (float v : avg) sum += v; }
            const float g = 1.0f + on * (std::min (1.0f, (float) (sum / look)) - 1.0f);
            lowest = std::min (lowest, g);
            for (int c = 0; c < nc; ++c)
            {
                const float y = line[c][(size_t) at] * g; line[c][(size_t) at] = x[c];
                io[c][i] = on > 0.99f ? std::max (-ceil, std::min (ceil, y)) : y;
            }
            if (++at == size) at = 0;
        }
        red = -gainToDb (lowest);
    }
private:
    double fs = 48000, sum = 0; int look = 1, size = 1, at = 0, w = 0;
    std::vector<float> line[2], mins, avg; PeakInterp peak[2];
    float env = 1, release = 0, drive = -1, on = -1, red = 0;
};
} // namespace vyno
