#pragma once
// DSP pur (aucune dépendance JUCE) : filtres biquad par bande + saturation localisée par bande.
// Le moteur tourne à la fréquence suréchantillonnée (le suréchantillonnage est fait par le processeur).
#include <algorithm>
#include <cmath>

namespace arpdeq
{
constexpr int kNumBands = 8;
constexpr double kPi = 3.14159265358979323846;

enum BandType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, NumBandTypes };

// Types de saturation (l'ordre doit correspondre à la liste du paramètre "sat")
enum SatType { SatTube = 0, SatTape, SatTransformer, SatConsole, SatDiode, SatHardClip,
               SatExciter, SatRectifier, SatFold, NumSatTypes };

inline const char* satName (int s)
{
    static const char* names[NumSatTypes] = { "Tube", "Tape", "Transformer", "Console", "Diode",
                                              "Hard Clip", "Exciter", "Rectifier", "Fold" };
    return names[(s >= 0 && s < NumSatTypes) ? s : 0];
}

inline bool typeHasGain  (int t) { return t == Bell || t == LowShelf || t == HighShelf; }
inline bool typeHasDrive (int t) { return t != LowCut && t != HighCut; }

struct BandSettings
{
    bool  enabled = false;
    int   type    = Bell;
    float freq    = 1000.0f;
    float gain    = 0.0f;   // dB
    float q       = 1.0f;
    float drive   = 0.0f;   // 0..1
    int   sat     = SatTube;
    bool  satOn   = true;   // ON/OFF du module Drive
};

// le paramètre "sat" n'offre que 2 positions : 0 = Tube, 1 = Console
constexpr int kNumSatChoices = 2;
inline int satFromChoice (int c) { return c == 1 ? SatConsole : SatTube; }

struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

enum class Shape { Peak, LowShelf, HighShelf, LowPass, HighPass, Notch, BandPass };

// Formules RBJ "Audio EQ Cookbook"
inline Coeffs design (Shape shape, double fs, double f, double gainDb, double q)
{
    f = std::max (5.0, std::min (f, fs * 0.45));
    q = std::max (q, 0.05);

    const double w0 = 2.0 * kPi * f / fs;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * q);
    const double A = std::pow (10.0, gainDb / 40.0);

    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

    switch (shape)
    {
        case Shape::Peak:
            b0 = 1 + alpha * A;  b1 = -2 * cw;  b2 = 1 - alpha * A;
            a0 = 1 + alpha / A;  a1 = -2 * cw;  a2 = 1 - alpha / A;
            break;
        case Shape::LowShelf:
        {
            const double sA = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + sA);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sA);
            a0 = (A + 1) + (A - 1) * cw + sA;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sA;
            break;
        }
        case Shape::HighShelf:
        {
            const double sA = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sA);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sA);
            a0 = (A + 1) - (A - 1) * cw + sA;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sA;
            break;
        }
        case Shape::LowPass:
            b0 = (1 - cw) / 2;  b1 = 1 - cw;  b2 = (1 - cw) / 2;
            a0 = 1 + alpha;     a1 = -2 * cw; a2 = 1 - alpha;
            break;
        case Shape::HighPass:
            b0 = (1 + cw) / 2;  b1 = -(1 + cw);  b2 = (1 + cw) / 2;
            a0 = 1 + alpha;     a1 = -2 * cw;    a2 = 1 - alpha;
            break;
        case Shape::Notch:
            b0 = 1;  b1 = -2 * cw;  b2 = 1;
            a0 = 1 + alpha;  a1 = -2 * cw;  a2 = 1 - alpha;
            break;
        case Shape::BandPass:   // gain crête 0 dB
            b0 = alpha;  b1 = 0;  b2 = -alpha;
            a0 = 1 + alpha;  a1 = -2 * cw;  a2 = 1 - alpha;
            break;
    }

    Coeffs c;
    c.b0 = b0 / a0;  c.b1 = b1 / a0;  c.b2 = b2 / a0;
    c.a1 = a1 / a0;  c.a2 = a2 / a0;
    return c;
}

inline Shape shapeFor (int type)
{
    switch (type)
    {
        case LowShelf:  return Shape::LowShelf;
        case HighShelf: return Shape::HighShelf;
        case LowCut:    return Shape::HighPass;
        case HighCut:   return Shape::LowPass;
        case Notch:     return Shape::Notch;
        default:        return Shape::Peak;
    }
}

inline Coeffs designBand (int type, double fs, double f, double gainDb, double q)
{
    return design (shapeFor (type), fs, f, typeHasGain (type) ? gainDb : 0.0, q);
}

// Filtre qui isole la zone de fréquences de la bande : c'est ce signal-là (et lui seul) qui est saturé.
inline Coeffs designExtractor (int type, double fs, double f, double q)
{
    if (type == LowShelf)  return design (Shape::LowPass,  fs, f, 0.0, 0.7071);
    if (type == HighShelf) return design (Shape::HighPass, fs, f, 0.0, 0.7071);
    return design (Shape::BandPass, fs, f, 0.0, std::max (0.3, std::min (q, 8.0)));
}

// |H(f)|^2 pour l'affichage de la courbe
inline double magnitudeSq (const Coeffs& c, double f, double fs)
{
    const double w = 2.0 * kPi * f / fs;
    const double cw = std::cos (w), c2 = std::cos (2.0 * w);
    const double num = c.b0 * c.b0 + c.b1 * c.b1 + c.b2 * c.b2
                     + 2.0 * (c.b0 * c.b1 + c.b1 * c.b2) * cw + 2.0 * c.b0 * c.b2 * c2;
    const double den = 1.0 + c.a1 * c.a1 + c.a2 * c.a2
                     + 2.0 * (c.a1 + c.a1 * c.a2) * cw + 2.0 * c.a2 * c2;
    return num / std::max (den, 1.0e-30);
}

// Courbes de saturation. Toutes ont une pente 1 autour de zéro : un signal faible ressort inchangé,
// seule la partie non linéaire (harmoniques, compression) est ajoutée au signal de l'EQ.
// x : signal de la bande déjà amplifié par le Drive. tf : état du filtre "Transformer" (graves).
inline double satCurve (int type, double x, double& tf, double tfCoef)
{
    switch (type)
    {
        case SatTape:          // compression très douce, harmoniques impaires, légère asymétrie
        {
            const double u = x + 0.06;
            return u / std::sqrt (1.0 + u * u) - 0.06 / std::sqrt (1.0 + 0.0036);
        }
        case SatTransformer:   // le grave sature fort (noyau magnétique, harmonique 3), le reste légèrement
        {
            tf += tfCoef * (x - tf);
            const double lo = tf, hi = x - tf;
            const double c = std::max (-1.0, std::min (1.0, lo / 1.5));
            return 1.5 * (c - c * c * c / 3.0) + std::tanh (hi * 0.3) / 0.3;
        }
        case SatConsole:       // classe A transistor : alternance négative qui sature plus tôt
            return x >= 0.0 ? std::tanh (x) : std::tanh (1.8 * x) / 1.8;
        case SatDiode:         // genou net, symétrique
            return x / std::sqrt (std::sqrt (1.0 + x * x * x * x));
        case SatHardClip:
            return std::max (-1.0, std::min (1.0, x));
        case SatExciter:       // ajout dosé d'harmoniques 2 et 3 (polynômes de Chebyshev)
        {
            const double u = std::tanh (x);
            return x + 0.55 * u * u + 0.35 * u * u * u;
        }
        case SatRectifier:     // redressement : octave supérieure
            return x + 0.75 * std::fabs (std::tanh (x));
        case SatFold:          // wavefolder sinusoïdal
            return std::sin (x);
        case SatTube:
        default:               // tube : tanh décalée, harmoniques paires + impaires
        {
            constexpr double b = 0.25;
            const double t = std::tanh (b);
            return (std::tanh (x + b) - t) / (1.0 - t * t);
        }
    }
}

struct Biquad
{
    Coeffs c;
    double z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    inline double process (double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

class EqEngine
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        dcR = 1.0 - 2.0 * kPi * 10.0 / fs;
        tfCoef = 1.0 - std::exp (-2.0 * kPi * 180.0 / fs);   // "Transformer" : seul le grave sous ~180 Hz sature
        fadeStep = (double) kSub / (fs * 0.03);               // fondu de 30 ms entre deux types
        envCoef  = 1.0 - std::exp (-1.0 / (fs * 0.040));      // mesure de niveau sur ~40 ms
        reset();
    }

    void reset()
    {
        for (auto& b : bands)
        {
            b.active = false;
            clearStates (b);
        }
    }

    // data : tableaux de canaux (1 ou 2), traités sur place
    void process (float* const* data, int numCh, int numSamples, const BandSettings* target)
    {
        numCh = std::min (numCh, 2);
        const double alpha = 1.0 - std::exp (-(double) kSub / (fs * 0.02));

        int pos = 0;
        while (pos < numSamples)
        {
            const int len = std::min (kSub, numSamples - pos);

            for (int b = 0; b < kNumBands; ++b)
                updateBand (bands[b], target[b], alpha);

            for (int ch = 0; ch < numCh; ++ch)
            {
                float* x = data[ch] + pos;

                for (int i = 0; i < len; ++i)
                {
                    double v = x[i];

                    for (int b = 0; b < kNumBands; ++b)
                    {
                        Band& bd = bands[b];
                        if (! bd.active)
                            continue;

                        double y = bd.eq[ch].process (v);

                        if (bd.useDrive)
                        {
                            // saturation de la zone (fréquence + Q) AVANT le gain de la bande : le taux de saturation
                            // ne dépend que du Drive, puis le gain de la bande monte (ou baisse) le son saturé.
                            const double s = bd.ext[ch].process (v);
                            const double x = s * bd.pre;
                            double ys = satCurve (bd.sat, x, bd.tf[ch], tfCoef) * bd.inv;

                            if (bd.fade < 1.0)   // fondu enchaîné lors d'un changement de type
                            {
                                double tf2 = bd.tfOld[ch];
                                const double yOld = satCurve (bd.satOld, x, tf2, tfCoef) * bd.inv;
                                bd.tfOld[ch] = tf2;
                                ys = yOld + (ys - yOld) * bd.fade;
                            }

                            // compensation automatique : la zone saturée garde le niveau de la zone d'origine
                            // (la saturation ajoute densité et harmoniques sans "manger" le gain de la bande)
                            bd.msIn[ch]  += envCoef * (s * s   - bd.msIn[ch]);
                            bd.msOut[ch] += envCoef * (ys * ys - bd.msOut[ch]);
                            const double mk = std::sqrt ((bd.msIn[ch] + 1.0e-14) / (bd.msOut[ch] + 1.0e-14));
                            ys *= std::max (0.5, std::min (bd.pre, mk));

                            // le résidu (harmoniques + densité) suit le gain de la bande, comme le reste de la zone
                            const double r = (ys - s) * bd.mix * bd.gmul;

                            const double out = r - bd.dcX[ch] + dcR * bd.dcY[ch];
                            bd.dcX[ch] = r;
                            bd.dcY[ch] = out;
                            y += out;
                        }

                        v = y;
                    }

                    x[i] = (float) v;
                }
            }

            pos += len;
        }
    }

private:
    static constexpr int kSub = 32;
    static constexpr double kMaxDriveDb = 30.0;

    struct Band
    {
        Biquad eq[2], ext[2];
        double dcX[2] = { 0, 0 }, dcY[2] = { 0, 0 };
        double tf[2] = { 0, 0 }, tfOld[2] = { 0, 0 };
        double msIn[2] = { 0, 0 }, msOut[2] = { 0, 0 };
        bool active = false, useDrive = false;
        int type = 0, sat = SatTube, satOld = SatTube;
        double f = 1000, g = 0, q = 1, d = 0;
        double pre = 1, inv = 1, mix = 0, fade = 1, gmul = 1;
    };

    static void clearStates (Band& b)
    {
        for (int c = 0; c < 2; ++c)
        {
            b.eq[c].reset();
            b.ext[c].reset();
            b.dcX[c] = b.dcY[c] = 0.0;
            b.tf[c] = b.tfOld[c] = 0.0;
            b.msIn[c] = b.msOut[c] = 0.0;
        }
        b.fade = 1.0;
    }

    void updateBand (Band& b, const BandSettings& t, double alpha)
    {
        // Drive effectif : coupé (avec un fondu, via le lissage) quand le module Drive est sur OFF
        const double dT = t.satOn ? (double) t.drive : 0.0;
        if (! t.enabled)
        {
            if (b.active)
            {
                b.active = false;
                clearStates (b);
            }
            return;
        }

        if (! b.active || b.type != t.type)
        {
            b.active = true;
            b.type = t.type;
            b.f = t.freq;  b.g = t.gain;  b.q = t.q;  b.d = dT;
            b.sat = b.satOld = t.sat;
            clearStates (b);
        }
        else
        {
            b.f = std::exp (std::log (b.f) + (std::log ((double) t.freq) - std::log (b.f)) * alpha);
            b.g += ((double) t.gain  - b.g) * alpha;
            b.q += ((double) t.q     - b.q) * alpha;
            b.d += (dT - b.d) * alpha;
        }

        if (t.sat != b.sat)
        {
            b.satOld = b.sat;
            b.sat = t.sat;
            b.fade = 0.0;
            for (int c = 0; c < 2; ++c)
                b.tfOld[c] = b.tf[c];
        }
        else if (b.fade < 1.0)
        {
            b.fade = std::min (1.0, b.fade + fadeStep);
        }

        const Coeffs c = designBand (b.type, fs, b.f, b.g, b.q);
        b.eq[0].c = c;
        b.eq[1].c = c;

        b.useDrive = typeHasDrive (b.type) && (b.d > 0.002 || dT > 0.002);

        if (b.useDrive)
        {
            const Coeffs e = designExtractor (b.type, fs, b.f, b.q);
            b.ext[0].c = e;
            b.ext[1].c = e;

            // Drive : 0 à +30 dB envoyés dans la courbe (puis compensés), et dosage progressif
            // sur le premier quart de la course pour qu'il n'y ait aucun saut au démarrage
            const double dd = std::max (0.0, std::min (1.0, b.d));
            b.pre = std::pow (10.0, dd * kMaxDriveDb / 20.0);
            b.inv = 1.0 / b.pre;
            b.mix = std::min (1.0, dd * 4.0);

            // gain linéaire de la bande, appliqué après la saturation
            b.gmul = typeHasGain (b.type) ? std::pow (10.0, b.g / 20.0) : 1.0;
        }
        else
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                b.ext[ch].reset();
                b.dcX[ch] = b.dcY[ch] = 0.0;
                b.tf[ch] = b.tfOld[ch] = 0.0;
                b.msIn[ch] = b.msOut[ch] = 0.0;
            }
        }
    }

    double fs = 44100.0;
    double dcR = 0.9986;
    double tfCoef = 0.02;
    double fadeStep = 0.02;
    double envCoef  = 0.001;
    Band bands[kNumBands];
};

} // namespace arpdeq
