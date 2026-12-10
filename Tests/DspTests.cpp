// Tests unitaires du noyau DSP Z-Drive — signaux synthétiques, aucune dépendance JUCE.
#include "../Source/Dsp/ZDriveDsp.h"
#include <cstdio>
#include <complex>
#include <vector>

using namespace plexis::zdrive;
using cplx = std::complex<double>;

static int failures = 0;
#define CHECK(cond, msg, ...) do { if (!(cond)) { ++failures; std::printf ("  FAIL: " msg "\n", ##__VA_ARGS__); } else std::printf ("  ok:   " msg "\n", ##__VA_ARGS__); } while (0)

static double FS = 48000.0;

static std::vector<float> sine (double f, double amp, int n)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (amp * std::sin (2.0 * kPi * f * i / FS));
    return v;
}

static double amplitudeAt (const std::vector<float>& x, double f, int len)
{
    cplx acc = 0; const int start = (int) x.size() - len;
    for (int i = 0; i < len; ++i) acc += (double) x[(size_t) (start + i)] * std::polar (1.0, -2.0 * kPi * f * i / FS);
    return 2.0 * std::abs (acc) / len;
}

static std::vector<float> run (ZDriveChannel& c, std::vector<float> x)
{
    int pos = 0, blk = 1;   // blocs de tailles irrégulières
    while (pos < (int) x.size())
    {
        const int n = std::min (blk, (int) x.size() - pos);
        c.process (x.data() + pos, n);
        pos += n; blk = (blk * 7 + 13) % 997 + 1;
    }
    return x;
}

static ZDriveChannel make (const Params& p, bool adaa = true)
{
    ZDriveChannel c; c.setParams (p, true); c.prepare (FS); c.setParams (p, true); c.setAdaaEnabled (adaa); return c;
}

// Réponse analytique linéaire (petit signal) de toute la chaîne, mêmes hypothèses que le modèle
static double analyticDb (const Params& p, double f)
{
    using namespace circuit;
    const cplx s (0.0, 2.0 * kPi * f);
    const double rf = rfFromGain (p.gain), rg = rgFromVoice (p.voice);
    const cplx hpIn  = s * kRbias * kCin / (1.0 + s * kRbias * kCin);
    const cplx iPerX = s * kCvoice / (1.0 + s * rg * kCvoice);
    const cplx lpCf  = 1.0 / (1.0 + s * rf * kCfb);
    const cplx lpG   = 1.0 / (1.0 + s * (1.0 + rf / rg) / (2.0 * kPi * kGbwHz));
    const cplx stage = 1.0 + rf * iPerX * lpCf * lpG;
    const cplx tone  = 1.0 / (1.0 + s * rToneFromKnob (p.tone) * kCtone);
    const cplx outHp = s * (kRoutSeries + kRvolume) * kCout / (1.0 + s * (kRoutSeries + kRvolume) * kCout);
    return linToDb (std::abs (hpIn * stage * tone * outHp) * volumeGain (p.volume));
}

static void fft (std::vector<cplx>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const cplx w = std::polar (1.0, -2.0 * kPi / (double) len);
        for (size_t i = 0; i < n; i += len)
        {
            cplx wk = 1;
            for (size_t k = 0; k < len / 2; ++k, wk *= w)
            {
                const cplx u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
        }
    }
}

// Énergie (dB re 1) hors harmoniques vraies de f0, bande 0..20 kHz : mesure du repliement
static double inharmonicDb (const std::vector<float>& y, double f0)
{
    const size_t N = 65536; std::vector<cplx> a (N);
    for (size_t i = 0; i < N; ++i)
        a[i] = (double) y[y.size() - N + i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) N));
    fft (a);
    std::vector<bool> masked (N / 2, false);
    for (int h = 1; h * f0 < FS / 2; ++h)
    {
        const int c = (int) std::lround (h * f0 * (double) N / FS);
        for (int d = -6; d <= 6; ++d) if (c + d >= 0 && c + d < (int) N / 2) masked[(size_t) (c + d)] = true;
    }
    double e = 0;
    for (size_t k = 1; k < N / 2; ++k)
        if (! masked[k] && (double) k * FS / (double) N < 20000.0) e += std::norm (a[k]);
    return 10.0 * std::log10 (e / ((double) N * (double) N) + 1e-30);
}

int main()
{
    const int N = 48000, L = 4800;

    std::printf ("[1] Réseau d'écrêtage : table et asymétrie\n");
    {
        const auto& t = ClipperTable::get();
        bool mono = true;
        for (double v = -5.9; v < 5.9; v += 0.0137) if (t.current (v + 0.0137) < t.current (v)) mono = false;
        CHECK (mono, "I(v) monotone croissant");
        CHECK (t.current (0.0) == 0.0, "I(0) = 0");
        const double vp = ClipperTable::positiveBranchVoltage (1e-3), vn = ClipperTable::negativeBranchVoltage (1e-3);
        std::printf ("      seuil @1 mA : branche + = %.3f V, branche - = %.3f V\n", vp, vn);
        CHECK (vp > vn && vp - vn > 0.28 && vp - vn < 0.42, "branche + plus haute d'une chute Schottky (%.3f V)", vp - vn);
        // cohérence table / formule : I(v = vp) ≈ 1 mA (R0 = 1 kΩ -> 1.0 V)
        CHECK (std::abs (t.current (vp) - 1.0) < 0.02, "I(+%.3f V) = %.3f mA", vp, t.current (vp));
        CHECK (std::abs (t.current (-vn) + 1.0) < 0.02, "I(-%.3f V) = %.3f mA", vn, t.current (-vn));
    }

    std::printf ("[2] Antidérivée et solveur\n");
    {
        const auto& t = ClipperTable::get();
        double maxErr = 0;
        for (double kLin : { 1000.0 / 501e3, 1000.0 / 100e3, 1.0 })
            for (double u = -4; u <= 4; u += 0.37)
            {
                const double v = t.solve (u, kLin, 0.0);
                maxErr = std::max (maxErr, std::abs (kLin * v + t.current (v) - u));
                const double h = 1e-4, d = (t.antiderivative (v + h, kLin) - t.antiderivative (v - h, kLin)) / (2 * h);
                maxErr = std::max (maxErr, std::abs (d - (kLin * v + t.current (v))) * 1e-3);
            }
        CHECK (maxErr < 1e-6, "g(v) = u résolu, G' = g (erreur max %.2e)", maxErr);
    }

    std::printf ("[3] Réponse linéaire (petit signal) = formule analytique\n");
    {
        Params p; p.gain = 0.2; p.voice = 0.5; p.tone = 1.0; p.volume = 1.0;
        // 6 kHz est testé à 96 kHz : le bilinéaire à 48 kHz y dévie d'~1 dB (déformation de fréquence, comportement attendu)
        for (double f : { 100.0, 300.0, 1000.0, 3000.0, 6000.0 })
        {
            FS = f > 5000.0 ? 96000.0 : 48000.0;
            auto c = make (p);
            const double amp = 1e-4;
            const double meas = linToDb (amplitudeAt (run (c, sine (f, amp, N)), f, L) / amp);
            const double ref = analyticDb (p, f);
            CHECK (std::abs (meas - ref) < 0.4, "%6.0f Hz (fs %.0f) : mesuré %+.2f dB, analytique %+.2f dB", f, FS, meas, ref);
        }
        FS = 48000.0;
    }

    std::printf ("[4] Contrôles : Voice, Tone, Volume, Gain\n");
    {
        auto g = [&] (Params p, double f) { auto c = make (p); const double a = 1e-4; return linToDb (amplitudeAt (run (c, sine (f, a, N)), f, L) / a); };
        Params p; p.gain = 0.5; p.volume = 1.0; p.tone = 1.0;
        p.voice = 0.0; const double lowV0 = g (p, 1000.0);
        p.voice = 1.0; const double lowV1 = g (p, 1000.0);
        CHECK (lowV1 > lowV0 + 3.0, "Voice ↑ : plus de gain à 1 kHz (%+.1f -> %+.1f dB)", lowV0, lowV1);
        Params q; q.gain = 0.0; q.volume = 1.0;
        q.tone = 0.0; const double t0 = g (q, 5000.0);
        q.tone = 1.0; const double t1 = g (q, 5000.0);
        CHECK (t1 > t0 + 6.0, "Tone ↑ : plus clair à 5 kHz (%+.1f -> %+.1f dB)", t0, t1);
        Params r; r.gain = 0.0; r.tone = 1.0;
        r.volume = 0.5; const double v5 = g (r, 1000.0);
        r.volume = 1.0; const double v10 = g (r, 1000.0);
        CHECK (std::abs ((v10 - v5) - linToDb (1.0 / audioTaper (0.5))) < 0.1, "Volume suit la loi log A (%.1f dB entre mi-course et max)", v10 - v5);
        CHECK (std::abs (audioTaper (0.5) - 0.15) < 0.005, "audioTaper(0,5) = %.3f", audioTaper (0.5));
        Params s; s.volume = 1.0; s.tone = 1.0; s.voice = 1.0;
        s.gain = 0.0; const double g0 = g (s, 1000.0);
        s.gain = 1.0; const double g1 = g (s, 1000.0);
        CHECK (g1 > g0 + 20.0, "Gain ↑ : +%.1f dB à 1 kHz", g1 - g0);
    }

    std::printf ("[5] Saturation : harmoniques, asymétrie, rails\n");
    {
        bool finite = true, mono = true; double prev = -1;
        for (int step = 0; step <= 5; ++step)
        {
            Params p; p.gain = step / 5.0; p.volume = 0.8; p.tone = 1.0; p.voice = 0.8;
            auto c = make (p);
            auto y = run (c, sine (220.0, 0.5, N));
            double pk = 0; for (float v : y) { if (! std::isfinite (v)) finite = false; pk = std::max (pk, (double) std::abs (v)); }
            const double f1 = amplitudeAt (y, 220.0, L), h3 = amplitudeAt (y, 660.0, L) / std::max (f1, 1e-12);
            std::printf ("      gain %.1f : crête %.3f, 3e/fond %.1f dB\n", p.gain, pk, linToDb (h3));
            if (step > 0 && h3 + 1e-9 < prev) mono = false;
            prev = h3;
        }
        CHECK (finite, "aucun NaN/Inf");
        CHECK (mono, "le 3e harmonique croît avec Gain");

        Params p; p.gain = 0.7; p.volume = 0.8; p.tone = 1.0; p.voice = 0.8;
        auto c = make (p);
        auto y = run (c, sine (220.0, 0.8, N));
        const double h2 = amplitudeAt (y, 440.0, L) / amplitudeAt (y, 220.0, L);
        double mx = -1e9, mn = 1e9; for (int i = N - L; i < N; ++i) { mx = std::max (mx, (double) y[(size_t) i]); mn = std::min (mn, (double) y[(size_t) i]); }
        CHECK (h2 > 1e-3, "2e harmonique présent (asymétrie) : %.1f dB", linToDb (h2));
        CHECK (std::abs (mx + mn) > 0.002, "crêtes asymétriques (+%.3f / %.3f)", mx, mn);
        // plafond théorique : rails 3,5 V, volume 0,8 -> la sortie reste bornée
        CHECK (mx < circuit::kRailVolts * volumeGain (0.8) / circuit::kVrefVolts + 0.05, "sortie bornée par les rails (%.3f)", mx);
    }

    std::printf ("[5b] Limiteur de rails : C1 et antidérivée\n");
    {
        double maxE = 0, maxJump = 0;
        for (double z = -6.0; z < 6.0; z += 0.01)
        {
            const double h = 1e-5, d = (RailLimiter::antiderivative (z + h) - RailLimiter::antiderivative (z - h)) / (2 * h);
            maxE = std::max (maxE, std::abs (d - RailLimiter::shape (z)));
            maxJump = std::max (maxJump, std::abs (RailLimiter::shape (z + 0.01) - RailLimiter::shape (z)));
        }
        CHECK (maxE < 1e-6, "F' = y (erreur %.1e)", maxE);
        CHECK (maxJump <= 0.0101, "y continu, pente <= 1");
        CHECK (std::abs (RailLimiter::shape (9.0) - circuit::kRailVolts) < 1e-12, "plafond = %.2f V", RailLimiter::shape (9.0));
    }

    std::printf ("[6] ADAA : repliement réduit\n");
    {
        Params p; p.gain = 0.8; p.volume = 0.6; p.tone = 1.0; p.voice = 1.0;
        const int M = 96000; const double f0 = 1234.567;
        auto a = make (p, true), b = make (p, false);
        const double withA = inharmonicDb (run (a, sine (f0, 0.6, M)), f0);
        const double without = inharmonicDb (run (b, sine (f0, 0.6, M)), f0);
        std::printf ("      énergie inharmonique : ADAA %.1f dB, naïf %.1f dB\n", withA, without);
        CHECK (withA < without - 3.0, "ADAA réduit le repliement de %.1f dB", without - withA);
    }

    std::printf ("[7] Bypass : fondu 8 ms, transparence\n");
    {
        Params p; p.gain = 0.7; auto c = make (p);
        const int blk = 4800; std::vector<float> x = sine (440.0, 0.3, N);
        c.process (x.data(), blk);
        Params q = p; q.active = false; c.setParams (q);
        std::vector<float> ref = sine (440.0, 0.3, N);
        c.process (x.data() + blk, N - blk);
        double err = 0; for (int i = blk + 1000; i < N; ++i) err = std::max (err, (double) std::abs (x[(size_t) i] - ref[(size_t) i]));
        CHECK (err == 0.0, "bypass établi = signal sec exact (erreur %.1e)", err);
        double step = 0; for (int i = blk; i < blk + 800; ++i) step = std::max (step, (double) std::abs (x[(size_t) i + 1] - x[(size_t) i]));
        CHECK (step < 0.12, "pas max pendant le fondu : %.3f (pas de clic)", step);
        // durée du fondu : exactement 8 ms
        LinearRamp r; r.prepare (FS, 8.0); r.setImmediate (1.0); r.setTarget (0.0);
        int cnt = 0; while (r.next() > 0.0) ++cnt;
        CHECK (std::abs (cnt - (int) (0.008 * FS)) <= 1, "rampe de %d échantillons (attendu %d)", cnt, (int) (0.008 * FS));
        // réactivation sans clic
        Params on = p; c.setParams (on);
        std::vector<float> z = sine (440.0, 0.3, N);
        c.process (z.data(), 2000);
        double step2 = 0; for (int i = 0; i < 1000; ++i) step2 = std::max (step2, (double) std::abs (z[(size_t) i + 1] - z[(size_t) i]));
        CHECK (step2 < 0.12, "réactivation : pas max %.3f", step2);
    }

    std::printf ("[8] Changements de paramètres sans clic\n");
    {
        Params p; p.gain = 0.0; p.volume = 0.7; auto c = make (p);
        std::vector<float> x = sine (330.0, 0.4, N);
        c.process (x.data(), N / 2);
        p.gain = 1.0; p.voice = 1.0; p.tone = 0.0; p.volume = 0.9; c.setParams (p);
        c.process (x.data() + N / 2, N / 2);
        double mxs = 0; for (int i = N / 2 - 4; i < N / 2 + 4000; ++i) mxs = std::max (mxs, (double) std::abs (x[(size_t) i + 1] - x[(size_t) i]));
        std::printf ("      pas max après balayage complet : %.3f\n", mxs);
        CHECK (mxs < 0.7, "pas max borné (%.3f)", mxs);
    }

    std::printf ("[9] Robustesse : fréquences d'échantillonnage, silence, valeurs extrêmes\n");
    {
        bool ok = true;
        for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            FS = sr; Params p; p.gain = 1.0; p.voice = 1.0; p.tone = 1.0; p.volume = 1.0;
            auto c = make (p);
            auto y = run (c, sine (1000.0, 1.0, (int) sr / 4));
            for (float v : y) if (! std::isfinite (v) || std::abs (v) > 40.0f) ok = false;
        }
        FS = 48000.0;
        CHECK (ok, "stable et fini à 44,1 / 48 / 96 / 192 kHz, gain max");
        Params p; auto c = make (p);
        std::vector<float> z ((size_t) N, 0.0f); run (c, z);
        double mx = 0; for (float v : z) mx = std::max (mx, (double) std::abs (v));
        CHECK (mx < 1e-9, "silence -> silence (%.1e)", mx);
        std::vector<float> big ((size_t) N); for (size_t i = 0; i < big.size(); ++i) big[i] = (i / 50) % 2 ? 100.0f : -100.0f;
        Params q; q.gain = 1.0; auto d = make (q); run (d, big);
        bool fin = true; for (float v : big) if (! std::isfinite (v)) fin = false;
        CHECK (fin, "carré ±100 (+40 dBFS) -> fini");
    }

    std::printf ("\n%s (%d échec%s)\n", failures == 0 ? "TOUS LES TESTS PASSENT" : "TESTS EN ÉCHEC", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
