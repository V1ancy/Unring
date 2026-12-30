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
        double red[2]; int k = 0;
        for (double ms : { 10.0, 300.0 })
        {
            ur::Engine::Params p; p.ringMs = ms;
            auto o = runEngine (mono (x), p);
            red[k++] = bandDb (x, 4950, 5050, n - lat, 32768) - bandDb (o.l, 4950, 5050, n, 32768);
        }
        check (red[1] < 2.5 && red[0] > red[1] + 4.0, "ring 300 ms: 25 ms bursts mostly kept (dB), cut at 10 ms", red[1]);
    }
    // 5. sensitivity: more of it, more reduction; at 0 % music passes
    {
        auto x = base;
        auto a = sine (n, 5000.0, 0.012f);
        for (size_t i = 0; i < n; ++i) x[i] += a[i];
        double red[3]; int k = 0;
        for (double q : { 0.0, 50.0, 100.0 }) { ur::Engine::Params p; p.sens = q; p.depthDb = 18; auto o = runEngine (mono (x), p); red[k++] = bandDb (x, 4950, 5050, n - lat) - bandDb (o.l, 4950, 5050, n); }
        check (red[0] < red[1] - 1.0 && red[1] < red[2] - 1.0, "sensitivity: 0 < 50 < 100 % (dB removed at 50 %)", red[1]);
    }
    // 6. the meter tells the deepest reduction, where it is, and holds the maximum until reset
    {
        auto x = base; auto a = sine (n, 5000.0, 0.2f);
        for (size_t i = 0; i < n; ++i) x[i] += i < n / 2 ? a[i] : 0.0f;
        ur::Engine e; ur::Engine::Params p; e.setParams (p); e.prepare (SR); e.setParams (p);
        auto l = x, r = x; double hz = 0, now = 0;
        for (size_t i = 0; i + 512 <= n; i += 512) { e.process (l.data() + i, r.data() + i, 512); if (i < n / 2) { hz = e.grNowHz.load(); now = e.grNowDb.load(); } }
        check (std::abs (hz - 5000.0) < 60.0 && now > 8.0, "meter: deepest reduction found at 5 kHz (dB)", now);
        check (e.grMaxDb.load() > 8.0 && e.grNowDb.load() < 3.0, "meter: maximum held after the resonance stops (dB)", e.grMaxDb.load());
        e.resetMax = true; e.process (l.data(), r.data(), 512);
        check (e.grMaxDb.load() < 3.0, "meter: reset (dB)", e.grMaxDb.load());
    }
    // 6b. plain noise is left alone: no random cuts
    {
        auto o = runEngine (mono (base), {});
        check (std::abs (bandDb (base, 2500, 12000, n - lat, 65536) - bandDb (o.l, 2500, 12000, n, 65536)) < 0.6, "noise left alone (dB removed)", bandDb (base, 2500, 12000, n - lat, 65536) - bandDb (o.l, 2500, 12000, n, 65536));
    }
    // 6c. wide: a broad bump is lowered by a smooth bell, a narrow peak is left to the other mode
    {
        auto x = noise (n, 0.05f, 9); std::mt19937 g (10); std::normal_distribution<float> d (0.0f, 1.0f);
        double y1 = 0, y2 = 0, x1 = 0, x2 = 0; const double w0 = 2 * ur::kPi * 3000 / SR, al = std::sin (w0) / 5.0;
        for (auto& v : x) { const double w = d (g), y = (al * w - al * x2 + 2 * std::cos (w0) * y1 - (1 - al) * y2) / (1 + al); x2 = x1; x1 = w; y2 = y1; y1 = y; v += 0.25f * (float) y; }
        ur::Engine::Params p; p.lo = 500; p.hi = 12000; p.wide = true;
        auto o = runEngine (mono (x), p);
        auto red = [&] (double a, double b) { return bandDb (x, a, b, n - lat, 65536) - bandDb (o.l, a, b, n, 65536); };
        check (red (2700, 3300) > 1.2, "wide: 3 kHz bump lowered (dB)", red (2700, 3300));
        check (red (700, 900) < 0.7 && red (9000, 11000) < 0.7, "wide: the rest is kept (dB)", red (700, 900));
        auto t = base; auto a = sine (n, 5000.0, 0.006f); for (size_t i = 0; i < n; ++i) t[i] += a[i];
        auto narrow = p; narrow.wide = false;
        auto ow = runEngine (mono (t), p), on = runEngine (mono (t), narrow);
        const double diff = bandDb (ow.l, 4970, 5030, n) - bandDb (on.l, 4970, 5030, n);
        check (diff > 1.5, "a thin peak is cut by narrow, not by wide (dB apart)", diff);
    }
    // 6d. five resonances of growing size: the biggest is held, the smallest is left alone
    {
        auto x = base; const double f[5] { 3000, 4100, 5600, 7600, 10300 }; const float a[5] { 0.05f, 0.004f, 0.02f, 0.003f, 0.0045f };
        for (int q = 0; q < 5; ++q) { auto t = sine (n, f[q], a[q]); for (size_t i = 0; i < n; ++i) x[i] += t[i]; }
        ur::Engine::Params p; p.lo = 2500; p.hi = 12000;
        auto o = runEngine (mono (x), p);
        auto red = [&] (double q) { return bandDb (x, q - 30, q + 30, n - lat, 65536) - bandDb (o.l, q - 30, q + 30, n, 65536); };
        check (red (3000) > 5.0, "five peaks: the most prominent is reduced (dB)", red (3000));
        int touched = 0; for (double q : f) touched += red (q) > 0.5;
        check (touched <= 3, "five peaks: at most three are touched", touched);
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

    // 10. the harmonics of a held note are left alone, a resonance between them is not
    for (double f0 : { 110.0, 220.0 })
    {
        std::vector<float> x (n, 0.0f);
        for (int h = 1; f0 * h < 18000.0; ++h)
            for (size_t i = 0; i < n; ++i) x[i] += 0.08f / (float) std::sqrt ((double) h) * (float) std::sin (2.0 * ur::kPi * f0 * h * i / SR + h * h);
        ur::Engine::Params p; p.lo = 400; p.hi = 12000;
        auto o = runEngine (mono (x), p);
        const double red = bandDb (x, 400, 12000, n - lat) - bandDb (o.l, 400, 12000, n);
        check (red < 1.0, "held note: harmonics kept (dB removed)", red);
        auto r = sine (n, 3630.0, 0.15f); auto y = x; for (size_t i = 0; i < n; ++i) y[i] += r[i];
        auto q = runEngine (mono (y), p);
        const double res = bandDb (y, 3610, 3650, n - lat) - bandDb (q.l, 3610, 3650, n);
        check (res > 4.0, "held note: a resonance between the harmonics is reduced (dB)", res);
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
        check (edge < 1.0, "band-limited: cutoff edge untouched (dB)", edge);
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

    // 13. repeated notes: with the release the reduction holds from one note to the next instead of pumping
    {
        auto x = base; auto a = sine (n, 3500.0, 0.2f);
        const size_t period = (size_t) (0.25 * SR);
        for (size_t i = 0; i < n; ++i) x[i] += a[i] * (float) std::exp (-(double) (i % period) / (0.035 * SR));
        double swing[2]; int k = 0;
        for (double ms : { 40.0, 200.0 })
        {
            ur::Engine e; ur::Engine::Params p; p.releaseMs = ms; p.ear = 0; e.setParams (p); e.prepare (SR); e.setParams (p);
            auto l = x, r = x; double lo = 99, hi = 0;
            const int bin = (int) std::lround (3500.0 / (SR / 2048));
            for (size_t i = 0; i + 512 <= n; i += 512)
            {
                e.process (l.data() + i, r.data() + i, 512);
                if (i > n / 2) { const double g = -e.gainDbAt (bin); lo = std::min (lo, g); hi = std::max (hi, g); }
            }
            swing[k++] = hi - lo;
        }
        check (swing[0] > 1.5 * swing[1], "release 200 ms: swing between notes (dB); at 40 ms:", swing[1]);
        std::printf ("      40 ms: %.2f\n", swing[0]);
    }
    // 14. ear: a small 3.3 kHz peak is caught although a bigger one stands at 9 kHz, which ear 0 prefers
    {
        auto x = base; auto a = sine (n, 3300.0, 0.0045f), b = sine (n, 9000.0, 0.012f);
        for (size_t i = 0; i < n; ++i) x[i] += a[i] + b[i];
        double red[3]; int k = 0;
        for (double ear : { 0.0, 50.0, 100.0 })
        {
            ur::Engine::Params p; p.ear = ear; auto o = runEngine (mono (x), p);
            red[k++] = bandDb (x, 3270, 3330, n - lat, 65536) - bandDb (o.l, 3270, 3330, n, 65536);
        }
        std::printf ("      ear 0 / 50 / 100: %.2f %.2f %.2f\n", red[0], red[1], red[2]);
        check (red[1] > red[0] + 1.0 && red[2] > red[1], "ear 50 %: small 3.3 kHz peak reduced (dB)", red[1]);
    }
    // 15. ear 100 %: noise and held notes still pass
    {
        ur::Engine::Params p; p.ear = 100;
        auto o = runEngine (mono (base), p);
        const double d = bandDb (base, 2500, 5000, n - lat, 65536) - bandDb (o.l, 2500, 5000, n, 65536);
        check (d < 0.6, "ear 100 %: noise left alone (dB removed)", d);
        std::vector<float> h1 (n, 0.0f);
        for (int h = 1; 220.0 * h < 18000.0; ++h)
            for (size_t i = 0; i < n; ++i) h1[i] += 0.08f / (float) std::sqrt ((double) h) * (float) std::sin (2.0 * ur::kPi * 220.0 * h * i / SR + h * h);
        auto q = runEngine (mono (h1), p);
        const double e = bandDb (h1, 2500, 5000, n - lat) - bandDb (q.l, 2500, 5000, n);
        check (e < 1.0, "ear 100 %: harmonics of a held note kept (dB removed)", e);
    }

    std::printf (failures ? "\n%d test(s) failed\n" : "\nall tests passed\n", failures);
    return failures ? 1 : 0;
}
