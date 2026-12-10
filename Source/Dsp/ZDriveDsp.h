// PLEXIS Labs — Z-Drive DSP core
// Modélisation "white-box" de la pédale d'overdrive Hermida Audio ZenDrive (schéma fourni).
// C++20 pur, sans dépendance JUCE : testable avec des signaux synthétiques.
// Double précision interne, aucune allocation dans le thread audio (la table de l'écrêteur
// est construite une seule fois dans prepare(), hors thread audio).
//
// ─── Schéma modélisé (signaux AC, référencés au bias de 4,5 V) ───────────────────────────
//
//  IN ─ Cin 470n ─┬─ (+) ╲                                        ┌─ Rtone 10k + Pot Tone 50k ─┬─ buffer ─ Cout 470n ─ 1k ─ Pot Vol 100k(A) ─ OUT
//                 │       ╲ MC1458 ──┬─ Vout ───────────────────┘                            3n3 │
//            470k → 4,5 V (bias)     │                                                          GND
//                                    │ Rétroaction (Vout → (−)), tous éléments EN PARALLÈLE :
//                                    │   • 1k + Pot Gain 500k (linéaire)           = Rf
//                                    │   • 100 pF                                  = Cf
//                                    │   • branche + : 2N7000 (diode) + 2×BAT41    (Vseuil ≈ 2,0 + 2×0,33 V)
//                                    │   • branche − : 1×BAT41 + 2N7000 (diode)    (Vseuil ≈ 2,0 +   0,33 V)
//                              (−) ──┴─ Rg = 1k + Pot Voice 10k, en série avec Cg 100n vers le bias 4,5 V
//
// ─── Mise en équation ─────────────────────────────────────────────────────────────────────
//   Ampli non inverseur : (−) = (+) = x   (x = signal d'entrée AC)
//   Courant dans la jambe de gain :  i = x / (Rg + 1/(s·Cg))        → passe-haut (fc = 1/(2π·Rg·Cg)) × 1/Rg
//   Le même courant traverse le réseau de rétroaction :  i = v/Rf + Iécr(v) + Cf·dv/dt
//   Sortie : Vout = x + v
//
// ─── Hypothèses documentées (le schéma ne les fixe pas) ───────────────────────────────────
//   1. Cf (100 pF) et le produit gain-bande de l'AOP (GBW) sont modélisés par deux passe-bas du 1er ordre
//      appliqués AU COURANT i, avant la non-linéarité. Exact en régime linéaire ; en saturation c'est
//      une approximation (les passe-bas ne sont pas "vus" par l'écrêteur), qui évite une boucle implicite.
//   2. Non-linéarité statique v = g⁻¹(i), g(v) = v/Rf + Iécr(v), évaluée par table (pas de 1 mV) ;
//      ADAA du 1er ordre via l'antidérivée exacte de l'inverse :  F(i) = i·v(i) − G(v(i)),  G' = g.
//   3. Les rails de l'AOP (9 V mono, plafond ≈ ±3,5 V autour du bias) : limiteur à genou parabolique, ADAA exact.
//   4. Sens des potentiomètres : Gain↑ = Rf↑ ; Voice↑ = Rvoice↓ (plus de gain médium, plus "serré") ;
//      Tone↑ = plus clair. Modifiable via les constantes kVoiceInverted / kToneInverted.
//   5. Niveaux : 0 dBFS ⇔ kVrefVolts (0,5 V crête) en entrée ET en sortie. Le potentiomètre de volume suit
//      une loi logarithmique A (≈ 15 % de la course de résistance à mi-course).
//   6. Valeurs semi-conducteurs = valeurs typiques de fiche technique (2N7000 : Vgs(th) ≈ 2,1 V à 1 mA ;
//      BAT41 : Vf ≈ 0,33 V à 1 mA). La dispersion réelle des 2N7000 (0,8–3 V) change le caractère.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace plexis::zdrive
{
constexpr double kPi = 3.14159265358979323846;

//==============================================================================
// Valeurs des composants (SI)
namespace circuit
{
    inline constexpr double kCin        = 470e-9;   // couplage d'entrée
    inline constexpr double kRbias      = 470e3;    // polarisation 4,5 V
    inline constexpr double kRvoice     = 10e3;     // pot Voice (linéaire)
    inline constexpr double kRvoiceStub = 1e3;
    inline constexpr double kCvoice     = 100e-9;   // vers le bias
    inline constexpr double kRgain      = 500e3;    // pot Gain (linéaire)
    inline constexpr double kRgainStub  = 1e3;
    inline constexpr double kCfb        = 100e-12;  // lissage HF de la boucle
    inline constexpr double kRtoneSeries = 10e3;
    inline constexpr double kRtone      = 50e3;     // pot Tone (linéaire)
    inline constexpr double kCtone      = 3.3e-9;
    inline constexpr double kCout       = 470e-9;
    inline constexpr double kRoutSeries = 1e3;
    inline constexpr double kRvolume    = 100e3;    // pot Volume (log A)

    inline constexpr double kGbwHz      = 1.1e6;    // MC1458, produit gain-bande typique
    inline constexpr double kRailKneeStart = 2.8;   // limiteur d'AOP : linéaire jusqu'ici...
    inline constexpr double kRailKneeEnd   = 4.2;   // ...genou parabolique jusqu'ici, plafond ensuite
    inline constexpr double kRailVolts  = 0.5 * (kRailKneeStart + kRailKneeEnd); // plafond = 3,5 V (≈ 1 V sous les rails, MC1458 @ 9 V)
    inline constexpr double kVrefVolts  = 0.5;      // 0 dBFS = 0,5 V crête

    // BAT41 (Schottky) : Vf ≈ 0,33 V @ 1 mA, ≈ 0,5 V @ 10 mA
    inline constexpr double kVt         = 0.025852;
    inline constexpr double kDiodeIs    = 1e-8;
    inline constexpr double kDiodeN     = 1.1;
    inline constexpr double kDiodeRs    = 6.0;
    // 2N7000 monté en diode (Vgs = Vds), interpolation EKV forte/faible inversion
    inline constexpr double kMosVth     = 2.0;
    inline constexpr double kMosK       = 0.2;      // A/V²
    inline constexpr double kMosN       = 1.3;      // pente de sous-seuil

    inline constexpr bool   kVoiceInverted = true;  // true : Voice↑ => Rvoice↓
    inline constexpr bool   kToneInverted  = true;  // true : Tone↑  => Rtone↓ (plus clair)
}

inline double dbToLin (double db) { return std::pow (10.0, db / 20.0); }
inline double linToDb (double lin) { return 20.0 * std::log10 (std::max (lin, 1.0e-12)); }

// Loi log A : r(0,5) = 0,15 ; r(0) = 0 ; r(1) = 1
inline double audioTaper (double p)
{
    constexpr double k = 3.4676;   // 2·ln(0,85/0,15)
    p = std::clamp (p, 0.0, 1.0);
    return (std::exp (k * p) - 1.0) / (std::exp (k) - 1.0);
}

// Résistances dérivées des boutons (0..1)
inline double rfFromGain (double g)  { return circuit::kRgainStub + circuit::kRgain * std::clamp (g, 0.0, 1.0); }
inline double rgFromVoice (double v)
{
    v = std::clamp (v, 0.0, 1.0);
    return circuit::kRvoiceStub + circuit::kRvoice * (circuit::kVoiceInverted ? 1.0 - v : v);
}
inline double rToneFromKnob (double t)
{
    t = std::clamp (t, 0.0, 1.0);
    return circuit::kRtoneSeries + circuit::kRtone * (circuit::kToneInverted ? 1.0 - t : t);
}
inline double volumeGain (double p)   // atténuation du pot (diviseur 1k + 100k, charge idéale)
{
    return audioTaper (p) * circuit::kRvolume / (circuit::kRoutSeries + circuit::kRvolume);
}

//==============================================================================
// Lisseur exponentiel (constante de temps ≈ timeMs / 4,6 pour 99 %)
class Smoother
{
public:
    void prepare (double sampleRate, double timeMs) { coeff = std::exp (-4.6 / (0.001 * timeMs * sampleRate)); }
    void setImmediate (double v) { current = target = v; }
    void setTarget (double v) { target = v; }
    double next() { current = target + coeff * (current - target); return current; }
    double getCurrent() const { return current; }
    double getTarget() const { return target; }

private:
    double coeff = 0.999, current = 0.0, target = 0.0;
};

// Rampe linéaire de durée exacte (fondu du bypass : 8 ms)
class LinearRamp
{
public:
    void prepare (double sampleRate, double timeMs) { step = 1.0 / std::max (1.0, 0.001 * timeMs * sampleRate); }
    void setImmediate (double v) { value = target = v; }
    void setTarget (double t) { target = t; }
    double next()
    {
        if (value < target) value = std::min (value + step, target);
        else if (value > target) value = std::max (value - step, target);
        return value;
    }
    double getCurrent() const { return value; }
    double getTarget() const { return target; }
    bool isIdleAt (double v) const { return value == v && target == v; }

private:
    double step = 0.01, value = 1.0, target = 1.0;
};

// Filtre 1er ordre TPT (bilinéaire, robuste à la modulation). hp = x − lp.
struct OnePole
{
    double G = 0.0, s = 0.0;
    void reset() { s = 0.0; }
    void set (double fs, double fc)
    {
        const double g = std::tan (kPi * std::min (fc, 0.49 * fs) / fs);
        G = g / (1.0 + g);
    }
    inline double lp (double x) { const double v = (x - s) * G; const double y = v + s; s = y + v; return y; }
    inline double hp (double x) { return x - lp (x); }
};

//==============================================================================
// Écrêteur de rétroaction : table Iécr(v) et antidérivée G(v), construites une fois.
//   Courants mis à l'échelle R0 = 1 kΩ  (u = i·R0, en volts) pour garder des nombres ~1.
class ClipperTable
{
public:
    static constexpr double kR0   = 1000.0;
    static constexpr double kVmax = 6.0;
    static constexpr int    kSize = 12001;              // pas de 1 mV, v = 0 à l'indice 6000
    static constexpr double kDv   = 2.0 * kVmax / (kSize - 1);

    static const ClipperTable& get() { static const ClipperTable t; return t; }

    // Tension de seuil d'une branche pour un courant donné (utilitaire de test)
    static double positiveBranchVoltage (double I) { return branchV (I, 2); }
    static double negativeBranchVoltage (double I) { return branchV (I, 1); }

    // Résout kLin·v + I(v) = u   (kLin = R0/Rf).  Newton sécurisé par bisection (g est monotone).
    double solve (double u, double kLin, double guess) const
    {
        double lo = -kVmax, hi = kVmax, v = std::clamp (guess, lo, hi);
        for (int it = 0; it < 60; ++it)
        {
            double slope = 0.0;
            const double f = kLin * v + evalI (v, slope) - u;
            slope += kLin;
            if (f > 0.0) hi = v; else lo = v;
            if (std::abs (f) < 1.0e-13 * (1.0 + std::abs (u))) break;
            double vn = v - f / slope;
            if (! (vn > lo && vn < hi)) vn = 0.5 * (lo + hi);
            if (std::abs (vn - v) < 1.0e-13) { v = vn; break; }
            v = vn;
        }
        return v;
    }

    // G(v) total = ∫ (kLin·v + I(v)) dv  (à une constante près)
    double antiderivative (double v, double kLin) const { return 0.5 * kLin * v * v + evalG (v); }

    double current (double v) const { double s; return evalI (v, s); }

private:
    ClipperTable() : i (kSize), g (kSize)
    {
        const int mid = (kSize - 1) / 2;
        for (int k = 0; k < kSize; ++k)
        {
            const double v = -kVmax + k * kDv;
            if (k == mid)        i[(size_t) k] = 0.0;
            else if (v > 0.0)    i[(size_t) k] =  kR0 * invertBranch (v, 2);   // 2N7000 + 2×BAT41
            else                 i[(size_t) k] = -kR0 * invertBranch (-v, 1);  // BAT41 + 2N7000
        }
        g[0] = 0.0;
        for (int k = 0; k + 1 < kSize; ++k)
            g[(size_t) k + 1] = g[(size_t) k] + 0.5 * (i[(size_t) k] + i[(size_t) k + 1]) * kDv;
    }

    static double diodeV (double I) { using namespace circuit; return kDiodeN * kVt * std::log1p (I / kDiodeIs) + I * kDiodeRs; }
    static double mosV (double I)
    {
        using namespace circuit;
        const double a = 2.0 * kMosN * kVt;
        return kMosVth + a * std::log (std::expm1 (std::sqrt (2.0 * I / kMosK) / a));
    }
    static double branchV (double I, int nDiodes) { return mosV (I) + nDiodes * diodeV (I); }

    static double invertBranch (double v, int nDiodes)
    {
        double lo = std::log (1.0e-40), hi = std::log (10.0);
        for (int it = 0; it < 64; ++it)
        {
            const double mid = 0.5 * (lo + hi);
            if (branchV (std::exp (mid), nDiodes) < v) lo = mid; else hi = mid;
        }
        return std::exp (0.5 * (lo + hi));
    }

    inline double evalI (double v, double& slope) const
    {
        const double pos = (std::clamp (v, -kVmax, kVmax) + kVmax) / kDv;
        const int k = std::min ((int) pos, kSize - 2);
        const double t = pos - k;
        const double a = i[(size_t) k], b = i[(size_t) k + 1];
        slope = (b - a) / kDv;
        return a + (b - a) * t;
    }
    inline double evalG (double v) const
    {
        const double pos = (std::clamp (v, -kVmax, kVmax) + kVmax) / kDv;
        const int k = std::min ((int) pos, kSize - 2);
        const double tv = (pos - k) * kDv;
        const double a = i[(size_t) k], b = i[(size_t) k + 1];
        return g[(size_t) k] + a * tv + 0.5 * (b - a) / kDv * tv * tv;   // exact pour I linéaire par morceaux
    }

    std::vector<double> i, g;
};

//==============================================================================
// Étage d'écrêtage de rétroaction avec ADAA du 1er ordre.
//   Entrée u = i·R0 (volts), sortie v (tension aux bornes du réseau de rétroaction).
//   F(u) = u·v(u) − G(v(u))  est l'antidérivée de v(u) (transformée de Legendre) ;
//   y = (F(u₁) − F(u₀)) / (u₁ − u₀).  F(u₀) est recalculée si Rf a changé (balayage de Gain).
class FeedbackClipper
{
public:
    void reset() { uPrev = 0.0; vPrev = 0.0; f0 = 0.0; kLinPrev = -1.0; }

    inline double process (double u, double kLin, bool adaa)
    {
        const auto& tab = ClipperTable::get();
        const double v1 = tab.solve (u, kLin, vPrev);
        if (! adaa) { vPrev = v1; uPrev = u; kLinPrev = -1.0; return v1; }

        if (kLin != kLinPrev)   // paramètres modifiés : F(u₀) sous les nouveaux paramètres
        {
            const double v0 = tab.solve (uPrev, kLin, vPrev);
            f0 = uPrev * v0 - tab.antiderivative (v0, kLin);
        }
        const double f1 = u * v1 - tab.antiderivative (v1, kLin);
        const double du = u - uPrev;
        const double y = std::abs (du) > 1.0e-6 ? (f1 - f0) / du
                                                : tab.solve (0.5 * (u + uPrev), kLin, v1);
        uPrev = u; vPrev = v1; f0 = f1; kLinPrev = kLin;
        return y;
    }

private:
    double uPrev = 0.0, vPrev = 0.0, f0 = 0.0, kLinPrev = -1.0;
};

// Limiteur de rails de l'AOP : linéaire jusqu'à a, genou parabolique (C1) jusqu'à b, plafond (a+b)/2.
//   y(z) = z                      |z| ≤ a
//   y(z) = a + d − d²/(2w)        a < |z| ≤ b     (d = |z| − a, w = b − a)
//   y(z) = a + w/2                |z| > b
// L'antidérivée F est polynomiale par morceaux -> ADAA du 1er ordre exact.
class RailLimiter
{
public:
    static double shape (double z)
    {
        constexpr double a = circuit::kRailKneeStart, w = circuit::kRailKneeEnd - circuit::kRailKneeStart;
        const double m = std::abs (z);
        double y;
        if (m <= a) y = m;
        else if (m <= a + w) { const double d = m - a; y = a + d - d * d / (2.0 * w); }
        else y = a + 0.5 * w;
        return z < 0.0 ? -y : y;
    }

    void reset() { zPrev = 0.0; fPrev = 0.0; }
    inline double process (double z, bool adaa)
    {
        if (! adaa) return shape (z);
        const double f = antiderivative (z), dz = z - zPrev;
        const double y = std::abs (dz) > 1.0e-6 ? (f - fPrev) / dz : shape (0.5 * (z + zPrev));
        zPrev = z; fPrev = f;
        return y;
    }

    static double antiderivative (double z)
    {
        constexpr double a = circuit::kRailKneeStart, w = circuit::kRailKneeEnd - circuit::kRailKneeStart;
        const double m = std::abs (z);
        if (m <= a) return 0.5 * m * m;
        if (m <= a + w) { const double d = m - a; return 0.5 * a * a + a * d + 0.5 * d * d - d * d * d / (6.0 * w); }
        return 0.5 * a * a + a * w + w * w / 3.0 + (a + 0.5 * w) * (m - a - w);
    }

private:
    double zPrev = 0.0, fPrev = 0.0;
};

//==============================================================================
struct Params
{
    double volume = 0.5;   // 0..1  (loi log A)
    double gain   = 0.4;   // 0..1  (linéaire, Rf = 1k..501k)
    double tone   = 0.6;   // 0..1
    double voice  = 0.5;   // 0..1
    bool   active = true;  // false = bypass (fondu 8 ms)
};

//==============================================================================
// Un canal de pédale. In-place, float en E/S, double en interne.
class ZDriveChannel
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        ClipperTable::get();   // construit la table ici, jamais dans le thread audio
        gainSm.prepare (fs, 20.0); voiceSm.prepare (fs, 20.0);
        toneSm.prepare (fs, 20.0); volSm.prepare (fs, 20.0);
        bypassRamp.prepare (fs, 8.0);
        inHp.set (fs, 1.0 / (2.0 * kPi * circuit::kRbias * circuit::kCin));
        outHp.set (fs, 1.0 / (2.0 * kPi * (circuit::kRoutSeries + circuit::kRvolume) * circuit::kCout));
        reset();
        setParams (params, true);
    }

    void reset()
    {
        inHp.reset(); gHp.reset(); lpCf.reset(); lpGbw.reset(); toneLp.reset(); outHp.reset();
        clipper.reset(); rail.reset();
    }

    void setParams (const Params& p, bool immediate = false)
    {
        params = p;
        gainSm.setTarget (p.gain);   voiceSm.setTarget (p.voice);
        toneSm.setTarget (p.tone);   volSm.setTarget (volumeGain (p.volume));
        bypassRamp.setTarget (p.active ? 1.0 : 0.0);
        if (immediate)
        {
            gainSm.setImmediate (p.gain);   voiceSm.setImmediate (p.voice);
            toneSm.setImmediate (p.tone);   volSm.setImmediate (volumeGain (p.volume));
            bypassRamp.setImmediate (p.active ? 1.0 : 0.0);
            updateCoefficients();
        }
    }

    void setAdaaEnabled (bool e) { adaaEnabled = e; }   // désactivable pour les tests de repliement

    void process (float* io, int n)
    {
        constexpr int kSub = 32;   // intervalle de mise à jour des coefficients
        int pos = 0;
        while (pos < n)
        {
            const int m = std::min (kSub, n - pos);

            if (bypassRamp.isIdleAt (0.0))   // bypass établi : aucun calcul, états remis à zéro
            {
                if (running) { reset(); running = false; }
                snapSmoothers();
                pos += m;
                continue;
            }
            if (! running) { updateCoefficients(); running = true; }
            updateCoefficients();

            for (int k = 0; k < m; ++k)
            {
                const double gS = gainSm.next(), vS = voiceSm.next();
                toneSm.next();
                const double volG = volSm.next();
                const double mix = bypassRamp.next();

                const double rf = rfFromGain (gS), rg = rgFromVoice (vS);
                const double dry = (double) io[pos + k];

                // Entrée : couplage AC, signal en volts
                const double x = inHp.hp (dry * circuit::kVrefVolts);

                // Jambe de gain : courant i = HP(x)/Rg, mis à l'échelle R0 ; Cf et GBW avant la non-linéarité
                double u = gHp.hp (x) * (ClipperTable::kR0 / rg);
                u = lpGbw.lp (lpCf.lp (u));

                // Réseau de rétroaction (écrêteur asymétrique, ADAA) puis rails de l'AOP
                const double v = clipper.process (u, ClipperTable::kR0 / rf, adaaEnabled);
                const double w = rail.process (x + v, adaaEnabled);

                // Tone (passe-bas passif), liaison de sortie, volume
                const double wet = outHp.hp (toneLp.lp (w)) * volG / circuit::kVrefVolts;

                io[pos + k] = (float) (dry + mix * (wet - dry));
            }
            pos += m;
        }
    }

    const Params& getParams() const { return params; }

private:
    void snapSmoothers()
    {
        gainSm.setImmediate (gainSm.getTarget());   voiceSm.setImmediate (voiceSm.getTarget());
        toneSm.setImmediate (toneSm.getTarget());   volSm.setImmediate (volSm.getTarget());
    }

    void updateCoefficients()
    {
        const double rf = rfFromGain (gainSm.getCurrent());
        const double rg = rgFromVoice (voiceSm.getCurrent());
        gHp.set    (fs, 1.0 / (2.0 * kPi * rg * circuit::kCvoice));
        lpCf.set   (fs, 1.0 / (2.0 * kPi * rf * circuit::kCfb));
        lpGbw.set  (fs, circuit::kGbwHz / (1.0 + rf / rg));
        toneLp.set (fs, 1.0 / (2.0 * kPi * rToneFromKnob (toneSm.getCurrent()) * circuit::kCtone));
    }

    double fs = 48000.0;
    Params params;
    bool adaaEnabled = true, running = true;
    Smoother gainSm, voiceSm, toneSm, volSm;
    LinearRamp bypassRamp;
    OnePole inHp, gHp, lpCf, lpGbw, toneLp, outHp;
    FeedbackClipper clipper;
    RailLimiter rail;
};

} // namespace plexis::zdrive
