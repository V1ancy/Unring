// Unring - spectral engine (no JUCE dependency, testable on its own).
//
// STFT, Hann analysis + synthesis, overlap 4, latency = N samples.
// Processing is done in the mid/side domain (stereo-linked mode applies the
// same gain to M and S, which is the same as the same gain on L and R).
//
// Detectors:
//   Ring   - excess above the local spectral envelope may ring freely on
//            attacks; the allowance then decays 20 dB per Ring time.
//   De-ess - in-range energy vs the rest of the spectrum, broadband reduction
//            down to the threshold.
//   Tame   - slow spectrum; broad bumps (+-1/6 oct) above the source's own
//            smooth curve (+-3/4 oct, log domain) are cut.
// Source (Ring and red zones): Mix compares a bin with the mean of its band, Solo with the
// neighbouring peaks, so the harmonics of a single voice are left alone. Empty bins are left out
// of every comparison, and nothing is reduced below -60 dBFS RMS (silence gate).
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
    enum Detector { ring = 0, deess = 1, tame = 2 };
    enum Channels { stereo = 0, mid = 1, side = 2, midSide = 3 };
    enum Source { mix = 0, solo = 1 };
    static constexpr int maxBins = 4097;

    struct Params
    {
        double lo = 2500, hi = 12000;
        int detector = ring, channels = stereo, source = mix;
        double ringMs = 60, deessThrDb = -8, speedMs = 800, depthDb = 9, diffuse = 0;
        bool delta = false, bypass = false;
    };

    // ---- display data (written by the audio thread, read by the UI)
    std::atomic<float> dispMag[maxBins] {}, dispGR[maxBins] {}, dispRisk[maxBins] {};
    std::atomic<int> displayBins { 0 };
    std::atomic<float> displayBinHz { 0 };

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
            allow[c].assign ((size_t) half + 1, 0.0f);
            prev[c].assign ((size_t) half + 1, 0.0f);
            slow[c].assign ((size_t) half + 1, 0.0f);
            gain[c].assign ((size_t) half + 1, 1.0f);
        }
        det.assign ((size_t) half + 1, 0.0f);
        cs.assign ((size_t) half + 2, 0.0);
        cc.assign ((size_t) half + 2, 0);
        lvl.assign ((size_t) half + 1, 0.0f);
        lg.assign ((size_t) half + 2, 0);
        for (int i = 2; i <= half + 1; ++i) lg[(size_t) i] = lg[(size_t) i / 2] + 1;
        st.assign ((size_t) lg[(size_t) half + 1] + 1, std::vector<float> ((size_t) half + 1, 0.0f));
        contentFloor = magRef * std::pow (10.0f, -110.0f / 20.0f);
        tmp.assign ((size_t) half + 1, 0.0f);
        wRange.assign ((size_t) half + 1, 0.0f);
        run.assign ((size_t) half + 1, 0);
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

        pos = 0;
        hopCount = 0;
        bypassMix = p.bypass ? 1.0f : 0.0f;
        rangeLo = rangeHi = -1;
        updateDerived();
    }

    int latency() const { return N; }
    int fftSize() const { return N; }

    void setParams (const Params& np)
    {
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

            const float target = p.bypass ? 1.0f : 0.0f;
            if (bypassMix < target) bypassMix = std::min (target, bypassMix + bypassStep);
            else if (bypassMix > target) bypassMix = std::max (target, bypassMix - bypassStep);

            const float wl = om + os, wr = om - os;
            L[i] = wl + (dl - wl) * bypassMix;
            R[i] = wr + (dr - wr) * bypassMix;

            if (++pos >= N) pos = 0;
            if (++hopCount >= hop)
            {
                hopCount = 0;
                frame();
            }
        }
    }

private:
    void updateDerived()
    {
        if (N == 0) return;
        const double hopSec = hop / sr;
        decay = (float) std::pow (10.0, -hopSec / (std::max (p.ringMs, 1.0) / 1000.0));
        rel = (float) (1.0 - std::exp (-hopSec / 0.04));
        slowC = (float) std::exp (-hopSec / (std::max (p.speedMs, 30.0) / 1000.0));
        riskC = (float) std::exp (-hopSec / 3.0);
        ringFrames = (std::max (p.ringMs, 1.0) / 1000.0) / hopSec;
        depth = (float) std::clamp (p.depthDb, 0.0, 24.0);
        diffuse = (float) std::clamp (p.diffuse, 0.0, 1.0);
        dthr = (float) p.deessThrDb;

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

    // Level a bin is compared with (before the threshold). Mix: mean of the band around it.
    // Solo: the highest peaks just below and just above it, so that ordinary harmonics of a
    // single voice, separated by valleys, are only reduced when one stands out from its neighbours.
    // Needs prefix (m, m) and buildMax (m). Returns false when there is nothing to compare with.
    bool surround (int k, double& env) const
    {
        const int hw = std::max (3, (int) std::lround (k * focusW));
        if (p.source != solo)
            return mean (std::max (0, k - hw), std::min (half, k + hw), env);

        const int span = std::max (2 * hw, 4);
        double sum = 0.0;
        int n = 0;
        const int la = std::max (0, k - hw - span), lb = k - hw - 1;
        if (lb >= la) { const float v = rangeMax (la, lb); if (v > contentFloor) { sum += v; ++n; } }
        const int ua = k + hw + 1, ub = std::min (half, k + hw + span);
        if (ub >= ua) { const float v = rangeMax (ua, ub); if (v > contentFloor) { sum += v; ++n; } }
        if (n == 0) return false;
        env = sum / n;
        return true;
    }

    void smoothGain (std::vector<float>& g, int k, float gt)
    {
        if (gt < g[(size_t) k]) g[(size_t) k] = gt;
        else g[(size_t) k] += (gt - g[(size_t) k]) * rel;
    }

    void detectRing (const std::vector<float>& m, int c)
    {
        auto& al = allow[c];
        auto& pv = prev[c];
        auto& g = gain[c];
        prefix (m, m);
        if (p.source == solo) buildMax (m);
        for (int k = 0; k <= half; ++k)
        {
            float gt = 1.0f;
            const float w = wRange[(size_t) k];
            double sur = 0.0;
            if (w > 0.0001f && gateOpen && m[(size_t) k] > contentFloor && surround (k, sur))
            {
                const float env = peakThr * (float) sur;
                const float ex = std::max (0.0f, m[(size_t) k] - env);
                float allowance = al[(size_t) k];
                if (ex > allowance && ex > pv[(size_t) k] * onset) allowance = ex;
                else allowance *= decay;
                al[(size_t) k] = allowance;
                pv[(size_t) k] = ex;
                float r = m[(size_t) k] > 0.0f ? std::min (1.0f, (env + std::min (ex, allowance)) / m[(size_t) k]) : 1.0f;
                const float gdb = std::max (20.0f * std::log10 (std::max (r, 1e-5f)), -depth);
                gt = std::pow (10.0f, gdb * w / 20.0f);
            }
            else
            {
                al[(size_t) k] *= decay;
                pv[(size_t) k] = 0.0f;
            }
            smoothGain (g, k, gt);
        }
    }

    void detectDeess (const std::vector<float>& m, int c)
    {
        auto& g = gain[c];
        double ein = 0.0, eout = 0.0;
        for (int k = 1; k <= half; ++k)
        {
            const double m2 = (double) m[(size_t) k] * m[(size_t) k];
            const double w = wRange[(size_t) k];
            ein += m2 * w;
            if (k * binHz > 80.0) eout += m2 * (1.0 - w);
        }
        const double rdb = 10.0 * std::log10 (std::max (ein, 1e-20) / std::max (eout, 1e-20));
        const double gate = (double) magRef * 0.001;
        const double over = (gateOpen && ein > gate * gate) ? std::max (0.0, rdb - dthr) : 0.0;
        const float grdb = (float) -std::min ((double) depth, over);
        for (int k = 0; k <= half; ++k)
            smoothGain (g, k, std::pow (10.0f, grdb * wRange[(size_t) k] / 20.0f));
    }

    void detectTame (const std::vector<float>& m, int c)
    {
        auto& sl = slow[c];
        auto& g = gain[c];
        for (int k = 0; k <= half; ++k)
        {
            sl[(size_t) k] = sl[(size_t) k] * slowC + m[(size_t) k] * m[(size_t) k] * (1.0f - slowC);
            tmp[(size_t) k] = 0.5f * std::log (std::max (sl[(size_t) k], 1e-18f));
            lvl[(size_t) k] = std::sqrt (sl[(size_t) k]);
        }
        prefix (tmp, lvl);
        const float gate = magRef * 0.0003f;
        for (int k = 0; k <= half; ++k)
        {
            float gt = 1.0f;
            const float w = wRange[(size_t) k];
            if (w > 0.0001f && gateOpen && sl[(size_t) k] > gate * gate)
            {
                int a = std::max (0, (int) std::floor (k * 0.891));
                int b = std::min (half, std::max (a + 2, (int) std::ceil (k * 1.122)));
                double midv = 0.0, env = 0.0;
                const bool okMid = mean (a, b, midv);
                a = std::max (0, (int) std::floor (k * 0.595));
                b = std::min (half, std::max (a + 8, (int) std::ceil (k * 1.682)));
                if (okMid && mean (a, b, env))
                {
                const float bdb = (float) ((midv - env) * 8.6858896);
                const float gdb = -std::min (depth, std::max (0.0f, bdb - 1.0f));
                gt = std::pow (10.0f, gdb * w / 20.0f);
                }
            }
            g[(size_t) k] += (gt - g[(size_t) k]) * 0.5f;
        }
    }

    void detect (const std::vector<float>& m, int c)
    {
        if (p.detector == deess) detectDeess (m, c);
        else if (p.detector == tame) detectTame (m, c);
        else detectRing (m, c);
    }

    void updateRisk (const std::vector<float>& m)
    {
        prefix (m, m);
        if (p.source == solo) buildMax (m);
        const float level = magRef * 0.001f;
        for (int k = 0; k <= half; ++k)
        {
            double sur = 0.0;
            const bool has = gateOpen && m[(size_t) k] > level && k * binHz > 60.0 && surround (k, sur);
            if (has && m[(size_t) k] > riskThr * (float) sur) ++run[(size_t) k];
            else run[(size_t) k] = 0;
            const float hit = run[(size_t) k] > ringFrames ? 1.0f : 0.0f;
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
            apply (0, gain[0]);
            apply (1, gain[0]);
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
                    apply (c, gain[c]);
                }
                else if (p.delta)
                    std::fill (spec[c].begin(), spec[c].end(), cpx());
            }
            gateOpen = open (procM ? meanSq[0] : meanSq[1]);
            updateRisk (procM ? mag[0] : mag[1]);
        }
        synth (0);
        synth (1);

        // display
        for (int k = 0; k <= half; ++k)
        {
            const float mm = p.channels == stereo ? det[(size_t) k] : (procM ? mag[0][(size_t) k] : mag[1][(size_t) k]);
            smMag[(size_t) k] = smMag[(size_t) k] * 0.8f + mm * 0.2f;
            float gs = 1.0f;
            if (procM) gs = gain[0][(size_t) k];
            if (procS) gs = std::min (gs, gain[1][(size_t) k]);
            smGR[(size_t) k] = smGR[(size_t) k] * 0.7f + 20.0f * std::log10 (std::max (gs, 1e-4f)) * 0.3f;
            dispMag[k].store (20.0f * std::log10 (std::max (smMag[(size_t) k] / magRef, 1e-5f)), std::memory_order_relaxed);
            dispGR[k].store (smGR[(size_t) k], std::memory_order_relaxed);
            dispRisk[k].store (risk[(size_t) k], std::memory_order_relaxed);
        }
    }

    // constants
    static constexpr double edge = 0.33;                 // soft range edges, octaves
    const float onset = std::pow (10.0f, 3.0f / 20.0f);  // +3 dB jump = new attack
    const float peakThr = std::pow (10.0f, 4.0f / 20.0f);
    const float riskThr = std::pow (10.0f, 6.0f / 20.0f);
    const double focusW = std::pow (2.0, 0.33 / 2.0) - 1.0;

    Params p;
    double sr = 48000, binHz = 23.4, rangeLo = -1, rangeHi = -1, ringFrames = 6;
    int N = 0, hop = 0, half = 0, pos = 0, hopCount = 0;
    float scale = 1, magRef = 1, decay = 0.5f, rel = 0.2f, slowC = 0.99f, riskC = 0.99f, depth = 9, diffuse = 0, dthr = -8;
    float bypassMix = 0;
    uint32_t rng = 0x1234567u;

    FFT fft;
    std::vector<float> win, in[2], out[2], dry[2], mag[2], allow[2], prev[2], slow[2], gain[2];
    std::vector<cpx> spec[2];
    std::vector<float> det, tmp, wRange, risk, smMag, smGR;
    std::vector<double> cs;
    std::vector<int> cc, lg;
    std::vector<float> lvl;
    std::vector<std::vector<float>> st;
    double meanSq[2] {};
    bool gateOpen = true;
    float contentFloor = 1e-6f;
    std::vector<int> run;
};
} // namespace ur
