// Unring - spectral engine (no JUCE dependency, testable on its own).
//
// STFT, Hann analysis, overlap 4 (and synthesis in spectral mode: latency = N samples; none in direct mode).
// Processing is done in the mid/side domain (stereo-linked mode applies the
// same gain to M and S, which is the same as the same gain on L and R).
//
// One detector. The power of every bin is averaged over 30 ms (8 ms on the way down) and the level of a narrow band around it (+-0.02 oct) is compared with
//   - the mean level of its surroundings (+-0.8 oct), and
//   - the peaks next to it (half an octave on each side), so that the harmonics of a single note,
//     which all stand out together, are left alone.
// Wide: the same comparison with a third-of-an-octave band against two octaves and a half: broad bumps of the
// tone are held by a wide, moving bell, narrow peaks are left alone.
// Choice: only the most prominent spots are treated, up to three in narrow (0.3 octave apart at least), one in wide. How far
// each frequency stands out is remembered over about a second, so the target is the one that keeps coming back.
// A chosen spot gets a rounded cut, as deep as it exceeds the margin at that moment, installed gradually over the
// Ring time: an attack passes, what rings on is held back. Empty bins are left out
// of the comparison, and nothing is reduced below -60 dBFS RMS (silence gate).
// Release: time the reduction takes to let go, given at 3 kHz; longer below, shorter above. At 40 ms it is the same everywhere (2.1).
// Ear: the margin and the ranking follow the sensitivity of hearing (ISO 226, 70 phon): a small peak around 3 kHz counts
// as much as a larger one at 8 kHz, and is remembered faster. At 0 every frequency is judged alike (2.1).
// Adaptive margin (narrow): in every third of an octave the peak that stands out most is noted; the upper quartile of those
// tells how rugged the sound is. A sound full of resonances raises the margin, so only what is unusual for it is treated.
// Two ways to apply the reduction. Direct: one minimum-phase dynamic bell per chosen spot, no latency, nothing is resynthesised.
// Spectral: gain on the STFT bins (N samples of latency), needed by Diffuse.
// Every reduction is capped at Depth. Cut <-> Diffuse: removed energy is either
// dropped or re-injected with a random phase.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace ur
{
using cpx = std::complex<float>;
constexpr double kPi = 3.14159265358979323846;

class FFT
{
public:
    void init (int size)
    {
        n = size;
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        rev.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
        {
            const double a = -2.0 * kPi * i / n;
            tw[(size_t) i] = cpx ((float) std::cos (a), (float) std::sin (a));
        }
    }

    // in place; inverse is unnormalised (result * n)
    void run (cpx* x, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
            if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    cpx w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const cpx u = x[i + j], v = x[i + j + half] * w;
                    x[i + j] = u + v;
                    x[i + j + half] = u - v;
                }
        }
    }

private:
    int n = 0;
    std::vector<int> rev;
    std::vector<cpx> tw;
};

class Engine
{
public:
    enum Channels { stereo = 0, mid = 1, side = 2, midSide = 3 };
    static constexpr int maxBins = 4097;

    struct Params
    {
        double lo = 2500, hi = 12000;
        int channels = stereo;
        bool wide = false;
        double sens = 50, ringMs = 30, depthDb = 9, diffuse = 0;   // sens in %
        double releaseMs = 200, ear = 50;                           // ear in %
        bool adaptive = true, direct = true;
        bool delta = false, bypass = false;
    };

    // ---- display data (written by the audio thread, read by the UI)
    std::atomic<float> dispMag[maxBins] {}, dispGR[maxBins] {}, dispRisk[maxBins] {};
    std::atomic<int> displayBins { 0 };
    std::atomic<float> displayBinHz { 0 };
    // deepest reduction right now (among what is audible), where it is, and the held maximum; dB, positive
    std::atomic<float> grNowDb { 0 }, grNowHz { 0 }, grMaxDb { 0 };
    std::atomic<bool> resetMax { false };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        N = sr > 64000.0 ? 4096 : 2048;
        hop = N / 4;
        half = N / 2;
        fft.init (N);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
        scale = 1.0f / ((float) N * 1.5f);
        magRef = (float) N / 4.0f;
        binHz = sr / N;

        for (int c = 0; c < 2; ++c)
        {
            in[c].assign ((size_t) N, 0.0f);
            out[c].assign ((size_t) N, 0.0f);
            dry[c].assign ((size_t) N, 0.0f);
            spec[c].assign ((size_t) N, cpx());
            mag[c].assign ((size_t) half + 1, 0.0f);
            slow[c].assign ((size_t) half + 1, 0.0f);
            gain[c].assign ((size_t) half + 1, 1.0f);
            score[c].assign ((size_t) half + 1, 0.0f);
            std::fill (std::begin (targets[c]), std::end (targets[c]), 0);
        }
        det.assign ((size_t) half + 1, 0.0f);
        cs.assign ((size_t) half + 2, 0.0);
        ci.assign ((size_t) half + 2, 0.0);
        cc.assign ((size_t) half + 2, 0);
        lvl.assign ((size_t) half + 1, 0.0f);
        lg.assign ((size_t) half + 2, 0);
        for (int i = 2; i <= half + 1; ++i) lg[(size_t) i] = lg[(size_t) i / 2] + 1;
        st.assign ((size_t) lg[(size_t) half + 1] + 1, std::vector<float> ((size_t) half + 1, 0.0f));
        contentFloor = magRef * std::pow (10.0f, -110.0f / 20.0f);
        cut.assign ((size_t) half + 1, 0.0f);
        excess.assign ((size_t) half + 1, 0.0f);
        wRange.assign ((size_t) half + 1, 0.0f);
        risk.assign ((size_t) half + 1, 0.0f);
        smMag.assign ((size_t) half + 1, 0.0f);
        smGR.assign ((size_t) half + 1, 0.0f);
        for (int k = 0; k < maxBins; ++k)
        {
            dispMag[k].store (0.0f, std::memory_order_relaxed);
            dispGR[k].store (0.0f, std::memory_order_relaxed);
            dispRisk[k].store (0.0f, std::memory_order_relaxed);
        }
        displayBins.store (half + 1);
        displayBinHz.store ((float) binHz);

        grNowDb = 0; grMaxDb = 0; grHold = 0;
        for (auto& ch : voices) for (auto& v : ch) v = Voice();
        directNow = wantsDirect(); swap = 1.0f; adapt = 0;
        pos = 0;
        hopCount = 0;
        bypassMix = p.bypass ? 1.0f : 0.0f;
        rangeLo = rangeHi = relDone = earDone = -1;
        for (auto* v : { &bias, &rankW, &scoreUp, &relC }) v->assign ((size_t) half + 1, 0.0f);
        updateDerived();
    }

    static bool isDirect (const Params& q) { return q.direct && q.diffuse <= 0.0; }
    int latency() const { return isDirect (p) ? 0 : N; }
    int fftSize() const { return N; }
    double gainDbAt (int bin, int c = 0) const { return 20.0 * std::log10 (std::max (gain[c][(size_t) bin], 1e-5f)); }   // tests

    void setParams (const Params& np)
    {
        if (np.channels != p.channels) for (auto& ch : voices) for (auto& v : ch) v = Voice();
        p = np;
        updateDerived();
    }

    void process (float* L, float* R, int n)
    {
        const float bypassStep = (float) (1.0 / (0.02 * sr));
        for (int i = 0; i < n; ++i)
        {
            const float l = L[i], r = R[i];
            in[0][(size_t) pos] = (l + r) * 0.5f;
            in[1][(size_t) pos] = (l - r) * 0.5f;
            const float om = out[0][(size_t) pos], os = out[1][(size_t) pos];
            out[0][(size_t) pos] = 0.0f;
            out[1][(size_t) pos] = 0.0f;
            const float dl = dry[0][(size_t) pos], dr = dry[1][(size_t) pos];
            dry[0][(size_t) pos] = l;
            dry[1][(size_t) pos] = r;

            if (directNow)
            {
                float m = in[0][(size_t) pos], s = in[1][(size_t) pos];
                const float m0 = m, s0 = s;
                if ((directTick++ & 15) == 0) glide();
                const bool linked = p.channels == stereo;
                if (linked || p.channels != side) for (auto& v : voices[0]) if (v.on) m = v.run (m, 0);
                if (linked) { for (auto& v : voices[0]) if (v.on) s = v.run (s, 1); }
                else if (p.channels != mid) for (auto& v : voices[1]) if (v.on) s = v.run (s, 0);
                if (p.delta) { m = m0 - m; s = s0 - s; }
                L[i] = (m + s); R[i] = (m - s);
                fadeTo (L[i], R[i], l, r, bypassStep);
            }
            else
            {
                const float wl = om + os, wr = om - os;
                L[i] = wl; R[i] = wr;
                fadeTo (L[i], R[i], dl, dr, bypassStep);
            }
            // changing engine: 5 ms out, 5 ms in
            if (directNow != wantsDirect())
            {
                swap = std::max (0.0f, swap - 4.0f * bypassStep);
                if (swap <= 0.0f)
                {
                    directNow = wantsDirect();
                    for (auto& ch : voices) for (auto& v : ch) v = Voice();
                    for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
                    for (auto& g : gain) std::fill (g.begin(), g.end(), 1.0f);
                }
            }
            else if (swap < 1.0f) swap = std::min (1.0f, swap + 4.0f * bypassStep);
            L[i] *= swap; R[i] *= swap;

            if (++pos >= N) pos = 0;
            if (++hopCount >= hop)
            {
                hopCount = 0;
                frame();
            }
        }
    }

private:
    // ---- direct mode: dynamic bells (state-variable filters, stable while they move)
    struct Voice
    {
        bool on = false;
        double f = 0, fGoal = 0, q = 10;
        float db = 0, dbGoal = 0;                       // db glides towards dbGoal at the pace of Ring / Release
        float a1 = 0, a2 = 0, a3 = 0, m1 = 0, z1[2] {}, z2[2] {};
        float run (float x, int c)
        {
            const float v3 = x - z2[c], v1 = a1 * z1[c] + a2 * v3, v2 = z2[c] + a2 * z1[c] + a3 * v3;
            z1[c] = 2.0f * v1 - z1[c]; z2[c] = 2.0f * v2 - z2[c];
            return x + m1 * v1;
        }
    };

    bool wantsDirect() const { return isDirect (p); }

    void fadeTo (float& l, float& r, float dl, float dr, float step)
    {
        const float target = p.bypass ? 1.0f : 0.0f;
        if (bypassMix < target) bypassMix = std::min (target, bypassMix + step);
        else if (bypassMix > target) bypassMix = std::max (target, bypassMix - step);
        l += (dl - l) * bypassMix;
        r += (dr - r) * bypassMix;
    }

    // every 16 samples: gains and frequencies move, coefficients follow
    void glide()
    {
        for (auto& ch : voices)
            for (auto& v : ch)
            {
                if (! v.on) continue;
                const double rel = std::max (40.0, relDone * std::clamp (std::pow (3000.0 / v.f, relSlope), 0.5, 2.0));
                const double ms = v.dbGoal < v.db ? std::max (p.ringMs, 1.0) : rel;
                v.db += (v.dbGoal - v.db) * (float) (1.0 - std::exp (-16000.0 / (sr * ms)));
                if (v.dbGoal >= 0.0f && v.db > -0.01f) { v = Voice(); continue; }
                v.f *= std::pow (v.fGoal / v.f, 1.0 - std::exp (-16.0 / (sr * 0.020)));
                const double A = std::pow (10.0, v.db / 40.0), g = std::tan (kPi * std::min (v.f, 0.49 * sr) / sr), k = 1.0 / (v.q * A);
                const double a1 = 1.0 / (1.0 + g * (g + k));
                v.a1 = (float) a1; v.a2 = (float) (g * a1); v.a3 = (float) (g * g * a1);
                v.m1 = (float) (k * (A * A - 1.0));
            }
    }

    // gives each chosen spot a bell: the one already there, otherwise a free one
    void place (int c, const double* depths, const double* widths)
    {
        auto& vs = voices[c];
        const double close = p.wide ? 0.4 : 0.12;
        bool used[maxVoices] {};
        for (int i = 0; i < maxTargets; ++i)
        {
            const int t = targets[c][i];
            if (t <= 0 || depths[i] < 0.02) continue;
            const double f = peakHz (c, t);
            int best = -1; double d = close;
            for (int j = 0; j < maxVoices; ++j)
                if (vs[j].on && ! used[j] && std::abs (std::log2 (f / vs[j].f)) < d) { d = std::abs (std::log2 (f / vs[j].f)); best = j; }
            if (best < 0) for (int j = 0; j < maxVoices; ++j) if (! vs[j].on) { best = j; break; }
            if (best < 0) continue;                     // all still letting go: next time
            auto& v = vs[best];
            used[best] = true;
            if (! v.on) { v = Voice(); v.on = true; v.f = f; }
            v.fGoal = f;
            const double w0 = 2.0 * kPi * std::min (f, 0.45 * sr) / sr;                    // same width as the spectral cut
            v.q = std::clamp (1.0 / (2.0 * std::sinh (0.34657 * 2.355 * widths[i] * w0 / std::sin (w0))), 0.5, 20.0);
            v.dbGoal = (float) (-depths[i] * wRange[(size_t) t]);
        }
        for (int j = 0; j < maxVoices; ++j) if (vs[j].on && ! used[j]) vs[j].dbGoal = 0.0f;
        // what the bells do right now, for the display and the meter
        auto& g = gain[c];
        std::fill (g.begin(), g.end(), 1.0f);
        for (auto& v : vs)
        {
            if (! v.on) continue;
            const double A = std::pow (10.0, v.db / 40.0);
            for (int k = 1; k <= half; ++k)
            {
                const double w = k * binHz / v.f, a = (1.0 - w * w) * (1.0 - w * w), b = w * w / (v.q * v.q);
                g[(size_t) k] *= (float) std::sqrt ((a + b * A * A) / (a + b / (A * A)));
            }
        }
    }

    // frequency of the peak near bin t, between the bins (a bell this narrow must not sit beside it)
    double peakHz (int c, int t) const
    {
        const auto& sl = slow[c];
        const int r = std::max (1, (int) std::lround (t * 0.02));
        int k = t;
        for (int i = std::max (2, t - r); i <= std::min (half - 2, t + r); ++i) if (sl[(size_t) i] > sl[(size_t) k]) k = i;
        const double a = std::log (sl[(size_t) k - 1] + 1e-20), b = std::log (sl[(size_t) k] + 1e-20), d = std::log (sl[(size_t) k + 1] + 1e-20);
        const double den = a - 2.0 * b + d;
        return (k + (den < -1e-9 ? std::clamp (0.5 * (a - d) / den, -0.5, 0.5) : 0.0)) * binHz;
    }

    // how rugged the sound is: moves the margin by -1 to +3 dB, over about a second and a half
    void adaptMargin()
    {
        double goal = 0.0;
        if (p.adaptive && ! p.wide)
        {
            if (! gateOpen) return;
            float top[64]; int n = 0;
            const double mid = std::sqrt (rangeLo * rangeHi), span = std::max (4.0, std::sqrt (rangeHi / rangeLo));
            const double hi = std::min ({ 16000.0, 0.45 * sr, mid * span }), lo = std::max (200.0, mid / span), third = std::pow (2.0, 1.0 / 3.0);
            for (double f = lo; f * third <= hi * 1.001 && n < 64; f *= third)
            {
                float m = -100.0f;
                for (int k = (int) std::ceil (f / binHz); k < f * third / binHz && k < half; ++k) m = std::max (m, excess[(size_t) k]);
                if (m > -50.0f) top[n++] = m;
            }
            if (n < 6) return;
            std::sort (top, top + n);
            goal = std::clamp (1.2 * (top[(n * 3) / 4] - 3.2), -1.0, 3.0);
        }
        adapt += (goal - adapt) * (1.0 - std::exp (-hop / (sr * 1.5)));
    }

    void updateDerived()
    {
        if (N == 0) return;
        const double hopSec = hop / sr;
        avgC = (float) std::exp (-hopSec / 0.030);
        const double rel = std::clamp (p.releaseMs, 40.0, 500.0);
        fallC = (float) std::exp (-hopSec / 0.008);
        ringC = (float) (1.0 - std::exp (-hopSec / (std::max (p.ringMs, 1.0) / 1000.0)));
        scoreC = (float) (1.0 - std::exp (-hopSec / (p.wide ? 1.5 : 0.7)));
        riskC = (float) std::exp (-hopSec / 3.0);
        // 60 % -> 2.4 dB above the surroundings for a resonance, 1.5 dB for a broad bump (which stands out less)
        baseMargin = p.wide ? 6.0 - 0.075 * std::clamp (p.sens, 0.0, 100.0) : 12.0 - 0.16 * std::clamp (p.sens, 0.0, 100.0);
        knee = p.wide ? 1.0 : 3.0;
        depth = (float) std::clamp (p.depthDb, 0.0, 24.0);
        diffuse = (float) std::clamp (p.diffuse, 0.0, 1.0);

        if (std::abs (rel - relDone) > 1e-9)
        {
            relDone = rel;
            const double slope = relSlope = 0.5 * std::clamp ((rel - 40.0) / 60.0, 0.0, 1.0);
            for (int k = 0; k <= half; ++k)
            {
                const double ms = std::max (40.0, rel * std::clamp (std::pow (3000.0 / std::max (k * binHz, 1.0), slope), 0.5, 2.0));
                relC[(size_t) k] = (float) (1.0 - std::exp (-hopSec / (ms / 1000.0)));
            }
        }
        const double ear = std::clamp (p.ear, 0.0, 100.0) * (p.wide ? 0.005 : 0.01);      // wide works with half the margins
        if (std::abs (ear - earDone) > 1e-9 || std::abs (scoreC - scoreDone) > 1e-9f)
        {
            earDone = ear; scoreDone = scoreC;
            for (int k = 0; k <= half; ++k)
            {
                const double b = ear * earDb (std::max (k * binHz, 1.0));
                bias[(size_t) k] = (float) b;
                rankW[(size_t) k] = (float) std::pow (2.0, b / 3.0);
                scoreUp[(size_t) k] = (float) (1.0 - std::pow (1.0 - (double) scoreC, std::pow (2.0, std::max (b, 0.0) / 4.0)));
            }
        }

        const double lo = std::clamp (std::min (p.lo, p.hi * 0.9), 20.0, 20000.0);
        const double hi = std::clamp (std::max (p.hi, lo * 1.1), 20.0, 20000.0);
        if (std::abs (lo - rangeLo) > 1e-9 || std::abs (hi - rangeHi) > 1e-9)
        {
            rangeLo = lo; rangeHi = hi;
            for (int k = 0; k <= half; ++k)
            {
                const double f = std::max (k * binHz, 1.0);
                const double a = std::clamp ((std::log2 (f / lo) + edge * 0.5) / edge, 0.0, 1.0);
                const double b = std::clamp ((std::log2 (hi / f) + edge * 0.5) / edge, 0.0, 1.0);
                wRange[(size_t) k] = (float) (a * b);
            }
        }
    }

    // how much more (or less) a peak is heard at f than at 1 kHz, dB: 70 phon contour of ISO 226:2003, raised by 1 dB, kept within -3 / +4.2
    static double earDb (double f)
    {
        static constexpr double hz[] { 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000 };
        static constexpr double db[] { -2.6, -1.5, -0.5, 0.2, 0.0, -2.3, -3.5, -0.3, 2.4, 3.2, 2.0, -1.3, -6.6, -11.5 };
        constexpr int last = 13;
        double v = db[0];
        if (f >= hz[last]) v = db[last];
        else if (f > hz[0])
        {
            int i = 0;
            while (f > hz[i + 1]) ++i;
            v = db[i] + (db[i + 1] - db[i]) * std::log (f / hz[i]) / std::log (hz[i + 1] / hz[i]);
        }
        return std::max (-3.0, v + 1.0);
    }

    void analyze (int c)
    {
        auto& s = spec[c];
        int idx = pos;
        double e = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const float x = in[c][(size_t) idx];
            e += (double) x * x;
            s[(size_t) i] = cpx (x * win[(size_t) i], 0.0f);
            if (++idx >= N) idx = 0;
        }
        meanSq[c] = e / N;
        fft.run (s.data(), false);
        for (int k = 0; k <= half; ++k) mag[c][(size_t) k] = std::abs (s[(size_t) k]);
    }

    void synth (int c)
    {
        auto& s = spec[c];
        fft.run (s.data(), true);
        int idx = pos;
        for (int i = 0; i < N; ++i)
        {
            out[c][(size_t) idx] += s[(size_t) i].real() * win[(size_t) i] * scale;
            if (++idx >= N) idx = 0;
        }
    }

    // Prefix sums over bins that hold content only: empty bins (above the cutoff of an MP3 or a
    // filtered sample, for instance) are left out of every comparison, so the edge of a cutoff
    // is not mistaken for a peak.
    void prefix (const std::vector<float>& v, const std::vector<float>& level)
    {
        cs[0] = 0.0;
        cc[0] = 0;
        for (int k = 0; k <= half; ++k)
        {
            const bool has = level[(size_t) k] > contentFloor;
            cs[(size_t) k + 1] = cs[(size_t) k] + (has ? v[(size_t) k] : 0.0f);
            cc[(size_t) k + 1] = cc[(size_t) k] + (has ? 1 : 0);
        }
    }

    // mean over the content bins of [a, b]; false when there are none
    bool mean (int a, int b, double& out) const
    {
        const int n = cc[(size_t) b + 1] - cc[(size_t) a];
        if (n <= 0) return false;
        out = (cs[(size_t) b + 1] - cs[(size_t) a]) / n;
        return true;
    }

    void buildMax (const std::vector<float>& m)
    {
        st[0] = m;
        for (size_t j = 1; j < st.size(); ++j)
        {
            const int w = 1 << (j - 1);
            for (int i = 0; i + 2 * w - 1 <= half; ++i)
                st[j][(size_t) i] = std::max (st[j - 1][(size_t) i], st[j - 1][(size_t) (i + w)]);
        }
    }

    float rangeMax (int a, int b) const
    {
        const int j = lg[(size_t) (b - a + 1)];
        return std::max (st[(size_t) j][(size_t) a], st[(size_t) j][(size_t) (b - (1 << j) + 1)]);
    }

    // excess[k]: how far (dB) a narrow band around bin k stands out, margin not included
    void measure (const std::vector<float>& m, int c)
    {
        auto& sl = slow[c];
        ci[0] = 0.0;
        for (int k = 0; k <= half; ++k)
        {
            const float e = m[(size_t) k] * m[(size_t) k];
            sl[(size_t) k] = e + (sl[(size_t) k] - e) * (e > sl[(size_t) k] ? avgC : fallC);
            lvl[(size_t) k] = std::sqrt (sl[(size_t) k]);
            ci[(size_t) k + 1] = ci[(size_t) k] + sl[(size_t) k];
        }
        prefix (sl, lvl);
        buildMax (sl);
        auto db = [] (double v) { return 10.0 * std::log10 (v + 1e-30); };
        for (int k = 0; k <= half; ++k)
        {
            float& ex = excess[(size_t) k];
            ex = -100.0f;
            double env = 0.0;
            if (! gateOpen || k * binHz < 30.0 || lvl[(size_t) k] < 30.0f * contentFloor) continue;
            const double around = p.wide ? wideOuterRatio : outerRatio;
            if (! mean (std::max (0, std::min (k - 4, (int) (k / around))), std::min (half, k + std::max (4, (int) std::lround (k * (around - 1.0)))), env)) continue;
            const int hw = std::max (1, (int) std::lround (k * ((p.wide ? wideRatio : innerRatio) - 1.0))), a = std::max (0, k - hw), b = std::min (half, k + hw);
            const double here = db ((ci[(size_t) b + 1] - ci[(size_t) a]) / (b - a + 1));
            double e = here - db (env);

            if (p.wide) { ex = (float) e; continue; }
            const int gap = std::max (3, (int) std::lround (k * 0.035)), span = std::max (6, (int) std::lround (k * (sideRatio - 1.0)));
            const int la = std::max (0, k - gap - span), lb = k - gap - 1, ua = k + gap + 1, ub = std::min (half, k + gap + span);
            double peaks = 0.0; int n = 0;
            if (lb >= la) { peaks += db (rangeMax (la, lb)); ++n; }
            if (ub >= ua) { peaks += db (rangeMax (ua, ub)); ++n; }
            if (n > 0) e = std::min (e, here - peaks / n + 7.0);
            ex = (float) e;
        }
    }

    // Which frequencies to work on. How far each one stands out is remembered over about a second, and only the
    // most prominent spots are kept: up to three in narrow, a single one in wide. Everything else is left untouched.
    void choose (int c)
    {
        auto& sc = score[c];
        auto& t = targets[c];
        const int most = p.wide ? 1 : maxTargets;
        const double apart = p.wide ? 0.6 : 0.3;
        if (gateOpen)
            for (int k = 0; k <= half; ++k)
            {
                const float hit = wRange[(size_t) k] > 0.5f ? (float) std::clamp (excess[(size_t) k] - margin + bias[(size_t) k], 0.0, 12.0) : 0.0f;
                sc[(size_t) k] += (hit - sc[(size_t) k]) * (hit > sc[(size_t) k] ? scoreUp[(size_t) k] : scoreC);
            }
        // the spots already being worked on are favoured a little, so that the choice does not flicker
        auto worth = [&] (int k)
        {
            const float v = sc[(size_t) k] * rankW[(size_t) k];
            for (int i = 0; i < maxTargets; ++i)
                if (t[i] > 0 && std::abs (std::log2 ((double) k / t[i])) < 0.06) return v * 1.35f;
            return v;
        };
        int found[maxTargets] {}; float val[maxTargets] {};
        for (int i = 0; i < most; ++i)
        {
            for (int k = 2; k < half; ++k)
            {
                if (sc[(size_t) k] < 0.25f) continue;
                bool ok = true;
                for (int j = 0; j < i; ++j) if (std::abs (std::log2 ((double) k / found[j])) < apart) ok = false;
                if (ok && worth (k) > val[i]) { val[i] = worth (k); found[i] = k; }
            }
            if (found[i] == 0) break;
            if (i > 0 && val[i] < 0.5f * val[0]) { found[i] = 0; break; }      // far behind the first: not a problem
        }
        for (int i = 0; i < maxTargets; ++i) t[i] = found[i];
    }

    void detect (const std::vector<float>& m, int c)
    {
        measure (m, c);
        if (c == 0 || p.channels == side) adaptMargin();
        margin = baseMargin + adapt;
        choose (c);
        double depths[maxTargets] {}, widths[maxTargets] {};
        std::fill (cut.begin(), cut.end(), 0.0f);
        const double near = p.wide ? 0.12 : 0.03, sigma = p.wide ? 0.28 : 0.055;       // octaves
        for (int i = 0; i < maxTargets; ++i)
        {
            const int t = targets[c][i];
            if (t <= 0) continue;
            // how much it stands out at this very moment sets the depth
            double ex = -100.0;
            const int r = std::max (1, (int) std::lround (t * (std::pow (2.0, near) - 1.0)));
            for (int k = std::max (1, t - r); k <= std::min (half, t + r); ++k) ex = std::max (ex, (double) excess[(size_t) k]);
            const double over = ex - margin + bias[(size_t) t];                                          // soft knee
            const double red = (p.wide ? 0.65 : 0.8) * (over > knee ? over : over > -knee ? (over + knee) * (over + knee) / (4.0 * knee) : 0.0);
            const double sure = std::clamp ((score[c][(size_t) t] - 0.25) / 0.75, 0.0, 1.0);
            const double d = std::min ((double) depth, red) * sure;
            if (d < 0.02) continue;
            const double bins = std::max (sigma, 1.2 / (t * 0.6931));                  // never thinner than the analysis
            depths[i] = d; widths[i] = bins;
            const int from = std::max (1, (int) (t * std::pow (2.0, -3.5 * bins))), to = std::min (half, (int) (t * std::pow (2.0, 3.5 * bins)) + 1);
            for (int k = from; k <= to; ++k)
            {
                const double x = std::log2 ((double) k / t) / bins;
                cut[(size_t) k] = std::max (cut[(size_t) k], (float) (d * std::exp (-0.5 * x * x)));
            }
        }
        if (directNow) { place (c, depths, widths); return; }
        auto& g = gain[c];
        for (int k = 0; k <= half; ++k)
        {
            const float target = -cut[(size_t) k] * wRange[(size_t) k];
            const float now = 20.0f * std::log10 (std::max (g[(size_t) k], 1e-5f));
            g[(size_t) k] = std::pow (10.0f, (now + (target - now) * (target < now ? ringC : relC[(size_t) k])) / 20.0f);
        }
    }

    // red zones: what stands out by more than 6 dB, averaged over 3 s, in the whole spectrum
    void updateRisk (const std::vector<float>& m)
    {
        const float level = magRef * 0.001f;
        for (int k = 0; k <= half; ++k)
        {
            const float hit = m[(size_t) k] > level && k * binHz > 60.0 && excess[(size_t) k] > (p.wide ? 2.5f : 6.0f) ? 1.0f : 0.0f;
            risk[(size_t) k] = risk[(size_t) k] * riskC + hit * (1.0f - riskC);
        }
    }

    float randPhase()
    {
        rng = rng * 1664525u + 1013904223u;
        return (float) (rng >> 8) * (float) (2.0 * kPi / 16777216.0);
    }

    void apply (int c, const std::vector<float>& g)
    {
        auto& s = spec[c];
        for (int k = 0; k <= half; ++k)
        {
            const float ge = (k > 0 && k < half) ? (g[(size_t) k - 1] + 2.0f * g[(size_t) k] + g[(size_t) k + 1]) * 0.25f
                                                 : g[(size_t) k];
            const cpx x = s[(size_t) k];
            cpx y = x * ge;
            if (diffuse > 0.0f && k > 0 && k < half)
            {
                const float r = mag[c][(size_t) k] * (1.0f - ge) * diffuse;
                const float ph = randPhase();
                y += cpx (r * std::cos (ph), r * std::sin (ph));
            }
            if (p.delta) y = x - y;
            if (k == 0 || k == half) y = cpx (y.real(), 0.0f);
            s[(size_t) k] = y;
            if (k > 0 && k < half) s[(size_t) (N - k)] = std::conj (y);
        }
    }

    void frame()
    {
        analyze (0);
        analyze (1);

        // silence gate: below -60 dBFS RMS nothing is reduced (the sound is still delayed)
        auto open = [] (double ms) { return ms > 1e-6; };
        bool procM = true, procS = false;
        if (p.channels == stereo)
        {
            gateOpen = open (meanSq[0] + meanSq[1]);
            for (int k = 0; k <= half; ++k)
                det[(size_t) k] = std::sqrt (mag[0][(size_t) k] * mag[0][(size_t) k] + mag[1][(size_t) k] * mag[1][(size_t) k]);
            detect (det, 0);
            if (! directNow) { apply (0, gain[0]); apply (1, gain[0]); }
            procS = false;
            updateRisk (det);
        }
        else
        {
            procM = p.channels == mid || p.channels == midSide;
            procS = p.channels == side || p.channels == midSide;
            for (int c = 0; c < 2; ++c)
            {
                if (c == 0 ? procM : procS)
                {
                    gateOpen = open (meanSq[c]);
                    detect (mag[c], c);
                    if (c == (procM ? 0 : 1)) updateRisk (mag[c]);
                    if (! directNow) apply (c, gain[c]);
                }
                else if (p.delta)
                    std::fill (spec[c].begin(), spec[c].end(), cpx());
            }
        }
        if (! directNow) { synth (0); synth (1); }

        // deepest reduction among the bins within 40 dB of the loudest one of the range
        {
            float top = 0, deep = 0;
            auto lvlOf = [&] (int k) { return p.channels == stereo ? det[(size_t) k] : std::max (procM ? mag[0][(size_t) k] : 0.0f, procS ? mag[1][(size_t) k] : 0.0f); };
            for (int k = 1; k < half; ++k) if (wRange[(size_t) k] > 0.01f) top = std::max (top, lvlOf (k));
            for (int k = 1; k < half; ++k)
            {
                float gk = 1.0f;
                if (procM) gk = gain[0][(size_t) k];
                if (procS) gk = std::min (gk, gain[1][(size_t) k]);
                const float lv = lvlOf (k);
                if (lv > top * 0.01f) deep = std::max (deep, 1.0f - gk);
            }
            const float now = -20.0f * std::log10 (std::max (1.0f - deep, 1e-4f));
            if (resetMax.exchange (false)) grHold = 0;
            grHold = std::max (grHold, now);
            grNowDb = now; grMaxDb = grHold;
            // the frequency shown is the first target, the one that stands out most
            const int at = procM && targets[0][0] > 0 ? targets[0][0] : procS ? targets[1][0] : 0;
            if (at > 0) grNowHz = (float) (at * binHz);
        }

        // display
        for (int k = 0; k <= half; ++k)
        {
            const float mm = p.channels == stereo ? det[(size_t) k] : (procM ? mag[0][(size_t) k] : mag[1][(size_t) k]);
            smMag[(size_t) k] = smMag[(size_t) k] * 0.8f + mm * 0.2f;
            float gs = 1.0f;
            if (procM) gs = gain[0][(size_t) k];
            if (procS) gs = std::min (gs, gain[1][(size_t) k]);
            smGR[(size_t) k] = std::min (20.0f * std::log10 (std::max (gs, 1e-4f)), smGR[(size_t) k] * 0.85f);
            dispMag[k].store (20.0f * std::log10 (std::max (smMag[(size_t) k] / magRef, 1e-5f)), std::memory_order_relaxed);
            dispGR[k].store (smGR[(size_t) k], std::memory_order_relaxed);
            dispRisk[k].store (risk[(size_t) k], std::memory_order_relaxed);
        }
    }

    // constants
    static constexpr double edge = 0.33;                 // soft range edges, octaves
    const double innerRatio = std::pow (2.0, 0.02), wideRatio = std::pow (2.0, 1.0 / 6.0), wideOuterRatio = std::pow (2.0, 1.2), outerRatio = std::pow (2.0, 0.8), sideRatio = std::pow (2.0, 0.5);

    Params p;
    double sr = 48000, binHz = 23.4, rangeLo = -1, rangeHi = -1, relDone = -1, earDone = -1, baseMargin = 4, margin = 4, adapt = 0, relSlope = 0, knee = 3;
    int N = 0, hop = 0, half = 0, pos = 0, hopCount = 0;
    float scale = 1, magRef = 1, avgC = 0.7f, fallC = 0.3f, ringC = 0.2f, scoreC = 0.02f, scoreDone = -1, riskC = 0.99f, depth = 9, diffuse = 0, grHold = 0;
    float bypassMix = 0;
    uint32_t rng = 0x1234567u;

    FFT fft;
    std::vector<float> win, in[2], out[2], dry[2], mag[2], slow[2], gain[2], score[2];
    std::vector<cpx> spec[2];
    std::vector<float> det, excess, cut, wRange, risk, smMag, smGR, bias, rankW, scoreUp, relC;
    std::vector<double> cs, ci;
    std::vector<int> cc, lg;
    std::vector<float> lvl;
    std::vector<std::vector<float>> st;
    double meanSq[2] {};
    static constexpr int maxTargets = 3, maxVoices = 6;
    Voice voices[2][maxVoices];
    bool directNow = true;
    unsigned directTick = 0;
    float swap = 1;
    int targets[2][maxTargets] {};
    bool gateOpen = true;
    float contentFloor = 1e-6f;
};
} // namespace ur
