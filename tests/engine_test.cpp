// Offline checks of the Unring engine.
// c++ -O2 -std=c++17 -ISource tests/engine_test.cpp -o engine_test && ./engine_test
#include "Engine.h"
#include <cstdio>
#include <random>

namespace
{
const double SR = 48000.0;
int failures = 0;

void check (bool ok, const char* what, double value)
{
    std::printf ("%s  %-58s %8.2f\n", ok ? "ok  " : "FAIL", what, value);
    if (! ok) ++failures;
}

struct Stereo { std::vector<float> l, r; };

Stereo runEngine (const Stereo& src, ur::Engine::Params p, int block = 512)
{
    ur::Engine e;
    e.setParams (p);
    e.prepare (SR);
    e.setParams (p);
    Stereo out = src;
    for (size_t i = 0; i < out.l.size(); i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, out.l.size() - i);
        e.process (out.l.data() + i, out.r.data() + i, n);
    }
    return out;
}

// energy (dB) of [f1, f2] over the last `len` samples, Hann window, with a delay offset
double bandDb (const std::vector<float>& x, double f1, double f2, size_t end, int len = 16384)
{
    ur::FFT f;
    f.init (len);
    std::vector<ur::cpx> b ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * ur::kPi * i / len);
        b[(size_t) i] = ur::cpx ((float) (x[end - (size_t) len + (size_t) i] * w), 0.0f);
    }
    f.run (b.data(), false);
    double e = 0;
    for (int k = (int) (f1 * len / SR); k <= (int) (f2 * len / SR); ++k) e += std::norm (b[(size_t) k]);
    return 10.0 * std::log10 (e + 1e-30);
}

std::vector<float> noise (size_t n, float amp, unsigned seed)
{
    std::mt19937 g (seed);
    std::normal_distribution<float> d (0.0f, amp);
    std::vector<float> v (n);
    // gentle pink-ish tilt: one-pole lowpass mixed with white
    float lp = 0;
    for (auto& s : v) { const float w = d (g); lp += 0.05f * (w - lp); s = 0.3f * w + 2.0f * lp; }
    return v;
}

std::vector<float> sine (size_t n, double f, float amp)
{
    std::vector<float> v (n);
    for (size_t i = 0; i < n; ++i) v[i] = amp * (float) std::sin (2.0 * ur::kPi * f * i / SR);
    return v;
}

// band-limited noise around fc (two-pole resonant bandpass)
std::vector<float> bandNoise (size_t n, double fc, double q, float amp, unsigned seed)
{
    std::mt19937 g (seed);
    std::normal_distribution<float> d (0.0f, 1.0f);
    const double w0 = 2.0 * ur::kPi * fc / SR, alpha = std::sin (w0) / (2.0 * q);
    const double b0 = alpha, b2 = -alpha, a0 = 1 + alpha, a1 = -2 * std::cos (w0), a2 = 1 - alpha;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    std::vector<float> v (n);
    for (auto& s : v)
    {
        const double x = d (g);
        const double y = (b0 * x + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        s = amp * (float) y;
    }
    return v;
}

Stereo mono (const std::vector<float>& v) { return { v, v }; }

double maxErr (const std::vector<float>& a, const std::vector<float>& ref, int delay, size_t from)
{
    double m = 0;
    for (size_t i = from; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - ref[i - (size_t) delay]));
    return m;
}
} // namespace

int main()
{
    const size_t n = (size_t) (SR * 3.0);
    const int lat = 2048;
    auto base = noise (n, 0.05f, 1);

    // 1. depth 0 = perfect reconstruction (latency N)
    {
        Stereo s { noise (n, 0.1f, 2), noise (n, 0.1f, 3) };
        ur::Engine::Params p; p.depthDb = 0;
        auto o = runEngine (s, p);
        check (maxErr (o.l, s.l, lat, 8192) < 1e-4 && maxErr (o.r, s.r, lat, 8192) < 1e-4, "null test, depth 0 (max error x1e6)",
               1e6 * std::max (maxErr (o.l, s.l, lat, 8192), maxErr (o.r, s.r, lat, 8192)));
    }
    // 2. bypass = delayed dry
    {
        Stereo s { noise (n, 0.1f, 4), noise (n, 0.1f, 5) };
        ur::Engine::Params p; p.bypass = true;
        auto o = runEngine (s, p);
        check (maxErr (o.l, s.l, lat, 8192) < 1e-6, "bypass = dry delayed by latency (max error x1e6)", 1e6 * maxErr (o.l, s.l, lat, 8192));
    }
    // 3. ring: sustained 5 kHz sine in range is reduced, a 300 Hz sine out of range is untouched
    {
        auto x = base;
        auto a = sine (n, 5000.0, 0.2f), b = sine (n, 300.0, 0.2f);
        for (size_t i = 0; i < n; ++i) x[i] += a[i] + b[i];
        ur::Engine::Params p;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 4950, 5050, n - lat) - bandDb (o.l, 4950, 5050, n);
        const double out = bandDb (x, 280, 320, n - lat) - bandDb (o.l, 280, 320, n);
        check (red > 6.0 && red < 9.6, "ring: sustained 5 kHz reduced (dB, depth 9)", red);
        check (std::abs (out) < 0.3, "ring: 300 Hz outside range untouched (dB)", out);
    }
    // 4. ring: short bursts (shorter than Ring) keep their attack
    {
        auto x = base;
        auto a = sine (n, 5000.0, 0.3f);
        const size_t burst = (size_t) (0.025 * SR), period = (size_t) (0.25 * SR);
        for (size_t i = 0; i < n; ++i)
            if (i % period < burst) x[i] += a[i] * (float) std::sin (ur::kPi * (double) (i % period) / burst);
        ur::Engine::Params p; p.ringMs = 120;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 4950, 5050, n - lat, 32768) - bandDb (o.l, 4950, 5050, n, 32768);
        check (red < 2.0, "ring: 25 ms bursts mostly kept (dB reduction)", red);
    }
    // 5. de-ess: loud sibilant band is pulled down, low content kept
    {
        auto x = sine (n, 200.0, 0.1f);
        auto s = bandNoise (n, 7000.0, 1.5, 0.6f, 7);
        const size_t period = (size_t) (0.4 * SR), len = (size_t) (0.15 * SR);
        for (size_t i = 0; i < n; ++i) if (i % period < len) x[i] += s[i];
        ur::Engine::Params p; p.detector = ur::Engine::deess; p.lo = 4500; p.hi = 10000; p.depthDb = 12;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 5000, 9000, n - lat, 65536) - bandDb (o.l, 5000, 9000, n, 65536);
        const double low = bandDb (x, 180, 220, n - lat, 65536) - bandDb (o.l, 180, 220, n, 65536);
        check (red > 3.0, "de-ess: sibilant band reduced (dB)", red);
        check (std::abs (low) < 0.3, "de-ess: 200 Hz untouched (dB)", low);
    }
    // 6. tame: broad 1 kHz bump is flattened, its surroundings kept
    {
        auto x = noise (n, 0.05f, 9);
        auto bump = bandNoise (n, 1000.0, 2.5, 0.25f, 10);
        for (size_t i = 0; i < n; ++i) x[i] += bump[i];
        ur::Engine::Params p; p.detector = ur::Engine::tame; p.lo = 300; p.hi = 5000; p.depthDb = 9; p.speedMs = 400;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 900, 1100, n - lat, 32768) - bandDb (o.l, 900, 1100, n, 32768);
        const double side = bandDb (x, 3500, 4500, n - lat, 32768) - bandDb (o.l, 3500, 4500, n, 32768);
        check (red > 2.0, "tame: 1 kHz bump reduced (dB)", red);
        check (red > side + 1.5, "tame: bump reduced more than 4 kHz (dB difference)", red - side);
    }
    // 6b. tame at 30 ms works hit by hit: it lets go between two short hits, where 800 ms keeps cutting
    {
        auto x = noise (n, 0.03f, 21);
        auto hit = bandNoise (n, 3500.0, 3.0, 0.4f, 22);
        const size_t period = (size_t) (0.5 * 48000), len = (size_t) (0.06 * 48000);
        for (size_t i = 0; i < n; ++i) if (i % period < len) x[i] += hit[i];
        auto between = [&] (double ms)   // removed / input, in the second half of the gaps (dB)
        {
            ur::Engine::Params p; p.detector = ur::Engine::tame; p.lo = 2000; p.hi = 8000; p.depthDb = 9; p.speedMs = ms; p.delta = true;
            auto o = runEngine (mono (x), p);
            double e = 0, r = 0;
            for (size_t i = 24000; i < n; ++i)
                if (const size_t k = i - (size_t) lat; k % period > period / 2 && k % period < period - 3000) { e += (double) o.l[i] * o.l[i]; r += (double) x[k] * x[k]; }
            return 10.0 * std::log10 (e / r + 1e-20);
        };
        const double diff = between (800) - between (30);
        check (diff > 6.0, "tame: 30 ms lets go between hits (dB less removed than 800 ms)", diff);
    }
    // 7. delta at depth 0 is silent
    {
        Stereo s { noise (n, 0.1f, 11), noise (n, 0.1f, 12) };
        ur::Engine::Params p; p.depthDb = 0; p.delta = true;
        auto o = runEngine (s, p);
        double m = 0;
        for (size_t i = 8192; i < n; ++i) m = std::max (m, (double) std::abs (o.l[i]));
        check (m < 1e-4, "delta at depth 0 is silent (max x1e6)", m * 1e6);
    }
    // 8. mid only: a side-only resonance is left alone
    {
        auto a = sine (n, 5000.0, 0.2f);
        Stereo s { base, base };
        for (size_t i = 0; i < n; ++i) { s.l[i] += a[i]; s.r[i] -= a[i]; }
        ur::Engine::Params p; p.channels = ur::Engine::mid;
        auto o = runEngine (s, p);
        const double red = bandDb (s.l, 4950, 5050, n - lat) - bandDb (o.l, 4950, 5050, n);
        check (std::abs (red) < 0.3, "mid mode: side-only 5 kHz untouched (dB)", red);
    }
    // 9. diffuse keeps more energy than cut
    {
        auto x = base;
        auto a = sine (n, 5000.0, 0.2f);
        for (size_t i = 0; i < n; ++i) x[i] += a[i];
        ur::Engine::Params p;
        auto cut = runEngine (mono (x), p);
        p.diffuse = 1.0;
        auto dif = runEngine (mono (x), p);
        const double d = bandDb (dif.l, 4800, 5200, n) - bandDb (cut.l, 4800, 5200, n);
        check (d > 1.0, "diffuse keeps more energy than cut around 5 kHz (dB)", d);
    }

    // 10. solo: the harmonics of a single sustained note are left alone, a resonance above them is not
    {
        auto note = [&] (bool withRes)
        {
            std::vector<float> x (n, 0.0f);
            for (int h = 1; h <= 40; ++h)
            {
                const double f = 220.0 * h;
                if (f > 20000) break;
                const float a = 0.08f / (float) std::sqrt ((double) h);
                for (size_t i = 0; i < n; ++i) x[i] += a * (float) std::sin (2.0 * ur::kPi * f * i / SR + h);
            }
            if (withRes) { auto r = sine (n, 3520.0 + 110.0, 0.12f); for (size_t i = 0; i < n; ++i) x[i] += r[i]; }
            return x;
        };
        ur::Engine::Params p; p.lo = 400; p.hi = 12000;
        auto x = note (false);
        auto mixOut = runEngine (mono (x), p);
        p.source = ur::Engine::solo;
        auto soloOut = runEngine (mono (x), p);
        const double inE = bandDb (x, 400, 12000, n - lat), mixRed = inE - bandDb (mixOut.l, 400, 12000, n),
                     soloRed = inE - bandDb (soloOut.l, 400, 12000, n);
        check (soloRed < 1.0 && soloRed < mixRed - 2.0, "solo: harmonics of a held note kept (dB, mix shown next)", soloRed);
        std::printf ("      (mix mode reduces the same note by %.2f dB)\n", mixRed);
        auto xr = note (true);
        auto resOut = runEngine (mono (xr), p);
        const double res = bandDb (xr, 3600, 3660, n - lat) - bandDb (resOut.l, 3600, 3660, n);
        check (res > 4.0, "solo: a resonance between the harmonics is still reduced (dB)", res);
    }
    // 11. band-limited material: the edge of a 16 kHz brickwall cutoff is not taken for a peak
    {
        const int len = 131072;
        auto w = noise ((size_t) len, 0.05f, 13);
        ur::FFT f; f.init (len);
        std::vector<ur::cpx> b ((size_t) len);
        for (int i = 0; i < len; ++i) b[(size_t) i] = ur::cpx (w[(size_t) i], 0.0f);
        f.run (b.data(), false);
        const int cut = (int) (16000.0 * len / SR);
        for (int k = cut; k <= len - cut; ++k) b[(size_t) k] = ur::cpx();
        f.run (b.data(), true);
        std::vector<float> x ((size_t) len);
        for (int i = 0; i < len; ++i) x[(size_t) i] = b[(size_t) i].real() / (float) len;
        ur::Engine::Params p; p.lo = 8000; p.hi = 20000; p.depthDb = 12;
        auto o = runEngine (mono (x), p);
        const double edge = bandDb (x, 15000, 15990, (size_t) len - lat) - bandDb (o.l, 15000, 15990, (size_t) len);
        check (edge < 1.0, "band-limited: cutoff edge untouched, Ring (dB)", edge);
        p.detector = ur::Engine::tame;
        auto t = runEngine (mono (x), p);
        const double edgeT = bandDb (x, 15000, 15990, (size_t) len - lat) - bandDb (t.l, 15000, 15990, (size_t) len);
        check (edgeT < 1.0, "band-limited: cutoff edge untouched, Tame (dB)", edgeT);
    }
    // 12. silence gate: a quiet ringing tone under -60 dBFS is left alone
    {
        auto x = sine (n, 5000.0, 0.0005f);
        auto nz = noise (n, 0.0002f, 14);
        for (size_t i = 0; i < n; ++i) x[i] += nz[i];
        ur::Engine::Params p;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 4950, 5050, n - lat) - bandDb (o.l, 4950, 5050, n);
        check (std::abs (red) < 0.3, "silence gate: quiet 5 kHz tone untouched (dB)", red);
    }

    std::printf (failures ? "\n%d test(s) failed\n" : "\nall tests passed\n", failures);
    return failures ? 1 : 0;
}
