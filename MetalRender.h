#pragma once
// Rendu procédural des matières (aucune dépendance JUCE) : aluminium brossé et boutons métalliques.
// Les images sont calculées pixel par pixel une seule fois, puis réutilisées par l'éditeur.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace metal
{
constexpr float kPi = 3.14159265358979f;

// générateur pseudo-aléatoire déterministe (même texture à chaque ouverture)
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed ? seed : 1u) {}
    float next()   // 0..1
    {
        s ^= s << 13;  s ^= s >> 17;  s ^= s << 5;
        return (float) (s & 0xffffff) / 16777216.0f;
    }
};

inline float clamp01 (float v) { return std::max (0.0f, std::min (1.0f, v)); }
inline float smooth (float e0, float e1, float x)
{
    const float t = clamp01 ((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// ── Aluminium brossé (brossage horizontal, très fin) ── sortie RGB 8 bits, opaque
// Trois échelles de stries + éclairage large et doux + ombre générale vers les bords.
inline void renderBrushedAluminium (int w, int h, std::vector<uint8_t>& rgb)
{
    rgb.assign ((size_t) w * (size_t) h * 3, 0);
    Rng rnd (2024);

    // moyenne glissante horizontale d'un bruit : donne des stries de longueur K
    auto streaks = [&] (std::vector<float>& out, int K)
    {
        std::vector<float> nz ((size_t) (w + K));
        for (auto& n : nz) n = rnd.next() - 0.5f;
        float acc = 0.0f;
        for (int i = 0; i < K; ++i) acc += nz[(size_t) i];
        const float norm = 3.4f / std::sqrt ((float) K);   // écart-type ~1 quelle que soit la longueur K
        for (int x = 0; x < w; ++x)
        {
            out[(size_t) x] = acc * norm;
            acc += nz[(size_t) (x + K)] - nz[(size_t) x];
        }
    };

    const int kFine = std::max (6, w / 90), kMid = std::max (20, w / 14), kLong = std::max (60, w / 3);
    std::vector<float> fine ((size_t) w), mid ((size_t) w), lng ((size_t) w), prevFine ((size_t) w, 0.0f);
    float rowPrev = 0.0f;

    for (int y = 0; y < h; ++y)
    {
        streaks (fine, kFine);
        if (y % 2 == 0) streaks (mid, kMid);     // les stries moyennes et longues couvrent ~2 lignes
        if (y % 3 == 0) streaks (lng, kLong);

        rowPrev = rowPrev * 0.35f + (rnd.next() - 0.5f) * 0.65f;   // fines lignes horizontales
        const float fy = (float) y / (float) h;

        for (int x = 0; x < w; ++x)
        {
            const float fx = (float) x / (float) w;

            // éclairage général : lumière en haut à gauche, reflet horizontal large et doux
            // le brossage horizontal renvoie la lumière en une large bande diagonale (marquée)
            const float x0 = 0.26f + 0.22f * fy;                          // axe de la bande lumineuse
            const float band = std::exp (-((fx - x0) * (fx - x0)) / (2.0f * 0.17f * 0.17f));
            const float band2 = std::exp (-((fx - x0 - 0.42f) * (fx - x0 - 0.42f)) / (2.0f * 0.10f * 0.10f));
            float v = 0.640f + 0.250f * band + 0.06f * band2 + 0.055f * (1.0f - fy) - 0.03f * fx;

            // ombre douce générale vers les bords
            const float ex = std::min (fx, 1.0f - fx) * (float) w / (float) h;
            const float ey = std::min (fy, 1.0f - fy);
            const float e  = std::min (ex, ey);
            v *= 0.84f + 0.16f * smooth (0.0f, 0.24f, e);

            // matière : stries fines, moyennes, longues + grain
            const float f = 0.6f * fine[(size_t) x] + 0.4f * prevFine[(size_t) x];
            v += 0.020f * f + 0.012f * mid[(size_t) x] + 0.010f * lng[(size_t) x]
               + 0.012f * rowPrev + (rnd.next() - 0.5f) * 0.008f;

            v = clamp01 (v);
            uint8_t* p = &rgb[((size_t) y * (size_t) w + (size_t) x) * 3];
            p[0] = (uint8_t) (255.0f * clamp01 (v * 0.962f));
            p[1] = (uint8_t) (255.0f * clamp01 (v * 0.970f));
            p[2] = (uint8_t) (255.0f * clamp01 (v * 0.985f));
        }
        prevFine.swap (fine);
    }
}

// ── Bouton cylindrique vu en légère perspective (rendu 3D par lancer de rayons) ──
// Repère : x à droite, y vers le bas de l'écran, z sortant de la façade. Le bouton (rayon 1)
// est posé sur la façade (z = 0). La caméra est inclinée de "tilt" : on voit le dessus du bouton
// (ellipse) et sa paroi inférieure, comme sur une photo de face légèrement plongeante.
struct Knob3D
{
    float tilt   = 0.48f;   // inclinaison de la vue (rad)
    float height = 0.72f;   // hauteur du cylindre (en rayons)
    float fillet = 0.11f;   // arrondi de l'arête supérieure
    float extent = 1.95f;   // demi-largeur de l'image (en rayons)
    int   ridges = 60;      // stries de préhension sur la paroi

    // centre du dessus du bouton, en rayons, par rapport au centre de l'image
    float topCentreY() const { return -height * std::sin (tilt); }
    float squash()     const { return std::cos (tilt); }
};

struct V3 { float x, y, z; };
inline V3 v3 (float x, float y, float z) { return { x, y, z }; }
inline V3 operator+ (V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator- (V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator* (V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 norm (V3 a) { const float l = std::sqrt (dot (a, a)); return l > 0 ? a * (1.0f / l) : a; }

// cylindre d'axe z, de z0 à z1, rayon ra, arêtes arrondies rb
inline float sdCyl (V3 p, float ra, float z0, float z1, float rb)
{
    const float hc = 0.5f * (z0 + z1), hh = 0.5f * (z1 - z0);
    const float dx = std::sqrt (p.x * p.x + p.y * p.y) - ra + rb;
    const float dz = std::fabs (p.z - hc) - hh + rb;
    const float ox = std::max (dx, 0.0f), oz = std::max (dz, 0.0f);
    return std::min (std::max (dx, dz), 0.0f) + std::sqrt (ox * ox + oz * oz) - rb;
}

inline void renderKnob3D (float diameterPx, const Knob3D& k, std::vector<float>& rgba, int& S)
{
    const float R = diameterPx * 0.5f;
    S = (int) std::ceil (2.0f * k.extent * R);
    rgba.assign ((size_t) S * (size_t) S * 4, 0.0f);

    const float st = std::sin (k.tilt), ct = std::cos (k.tilt);
    const V3 ex = v3 (1, 0, 0);
    const V3 ey = v3 (0, ct, -st);     // vers le bas de l'écran
    const V3 vd = v3 (0, -st, -ct);    // direction de visée

    auto sdf = [&] (V3 p)
    {
        return sdCyl (p, 1.0f, -0.2f, k.height, k.fillet);
    };

    // lumières (repère façade) : principale en haut à gauche, devant
    const V3 Ld  = norm (v3 (-0.45f, -0.65f, 0.62f));
    const V3 key = norm (v3 (-0.50f, -0.70f, 0.50f));
    const V3 fil = norm (v3 ( 0.75f, -0.35f, 0.55f));
    const V3 bot = norm (v3 ( 0.10f,  0.85f, 0.50f));

    // environnement de studio : ce qui se reflète dans le métal
    auto env = [&] (V3 r)
    {
        const float up = -r.y;
        float e = 0.22f + 0.50f * smooth (-0.5f, 0.9f, up);
        e = e + (0.62f - e) * smooth (0.10f, -0.35f, r.z);          // reflet de la façade (aluminium clair)
        e += 1.50f * std::exp (-(1.0f - dot (r, key)) * 8.0f);       // boîte à lumière principale
        e += 0.55f * std::exp (-(1.0f - dot (r, fil)) * 5.0f);       // contre-jour doux à droite
        e += 0.30f * std::exp (-(1.0f - dot (r, bot)) * 6.0f);       // renvoi du bas
        e -= 0.10f * std::exp (-(r.x + 0.9f) * (r.x + 0.9f) * 8.0f) * smooth (-0.2f, 0.3f, r.y); // zone sombre à gauche (contraste)
        return e;
    };

    // micro-sillons de tournage
    std::vector<float> rings (512);
    {
        Rng rnd (4242);
        float prev = 0.0f;
        for (auto& r : rings) { prev = prev * 0.5f + (rnd.next() - 0.5f); r = prev; }
    }

    const float shX = -Ld.x / Ld.z * k.height * 0.85f;
    const float shY = -Ld.y / Ld.z * k.height * 0.85f;

    constexpr int SS = 3;
    for (int py = 0; py < S; ++py)
    {
        for (int px = 0; px < S; ++px)
        {
            float aR = 0, aG = 0, aB = 0, aA = 0;

            for (int j = 0; j < SS; ++j)
            for (int i = 0; i < SS; ++i)
            {
                const float sx = ((float) px + ((float) i + 0.5f) / SS - (float) S * 0.5f) / R;
                const float sy = ((float) py + ((float) j + 0.5f) / SS - (float) S * 0.5f) / R;
                const V3 o = ex * sx + ey * sy - vd * 4.0f;

                float t = 0.0f;
                bool hit = false;
                for (int it = 0; it < 96 && t < 9.0f; ++it)
                {
                    const V3 p = o + vd * t;
                    if (p.z < -0.05f) break;
                    const float d = sdf (p);
                    if (d < 0.0008f) { hit = true; break; }
                    t += d * 0.9f;
                }

                if (! hit)
                {
                    // façade : ombre portée douce + occlusion au pied du bouton
                    const float tp = o.z / ct;
                    const V3 P = o + vd * tp;
                    const float ds = std::sqrt ((P.x - shX) * (P.x - shX) + (P.y - shY) * (P.y - shY));
                    float sh = 0.46f * (1.0f - smooth (0.65f, 1.55f, ds));
                    // l'ombre s'éteint avant le bord de l'image (pas de carré visible)
                    const float edge = std::max (std::fabs (sx), std::fabs (sy)) / k.extent;
                    sh *= 1.0f - smooth (0.80f, 0.98f, edge);
                    const float rp = std::sqrt (P.x * P.x + P.y * P.y);
                    const float ao = 0.45f * (1.0f - smooth (1.04f, 1.30f, rp));
                    aA += 1.0f - (1.0f - sh) * (1.0f - ao);
                    continue;
                }

                const V3 p = o + vd * t;
                const float e = 0.0015f;
                V3 n = norm (v3 (sdf (p + v3 (e, 0, 0)) - sdf (p - v3 (e, 0, 0)),
                                 sdf (p + v3 (0, e, 0)) - sdf (p - v3 (0, e, 0)),
                                 sdf (p + v3 (0, 0, e)) - sdf (p - v3 (0, 0, e))));

                const float rad = std::sqrt (p.x * p.x + p.y * p.y);
                const float phi = std::atan2 (p.y, p.x);
                const bool  side = std::fabs (n.z) < 0.35f;

                // stries verticales sur la paroi
                if (side && k.ridges > 0 && p.z > 0.04f)
                {
                    const float d = 0.22f * std::sin ((float) k.ridges * phi);
                    const float c = std::cos (d), s = std::sin (d);
                    n = norm (v3 (n.x * c - n.y * s, n.x * s + n.y * c, n.z));
                }

                // reflet anisotrope : flou le long des sillons (circulaires)
                const V3 T = norm (v3 (-p.y, p.x, 0.0f));
                float refl = 0.0f;
                for (int q = -2; q <= 2; ++q)
                {
                    const V3 nn = norm (n + T * ((float) q * (side ? 0.05f : 0.22f)));
                    const V3 r = vd - nn * (2.0f * dot (vd, nn));
                    refl += env (r);
                }
                refl /= 5.0f;

                const float diff = std::max (0.0f, dot (n, Ld));
                float L = 0.80f * refl + 0.20f * (0.30f + 0.80f * diff);

                if (! side && n.z > 0.9f)   // dessus : sillons concentriques
                    L += 0.030f * rings[(size_t) std::min (511.0f, rad * 300.0f)];
                if (side)                   // paroi un peu plus sombre en bas (occlusion vers la façade)
                    L *= 0.62f + 0.38f * smooth (0.0f, 0.40f, p.z);

                L = L / (1.0f + 0.18f * L);   // compression douce des hautes lumières
                aR += clamp01 (L * 0.955f);
                aG += clamp01 (L * 0.968f);
                aB += clamp01 (L * 0.990f);
                aA += 1.0f;
            }

            constexpr float n = (float) (SS * SS);
            float* out = &rgba[((size_t) py * (size_t) S + (size_t) px) * 4];
            const float a = aA / n;
            if (a > 0.0f)
            {
                out[0] = clamp01 (aR / n / a);
                out[1] = clamp01 (aG / n / a);
                out[2] = clamp01 (aB / n / a);
            }
            out[3] = clamp01 (a);
        }
    }
}


// ── Bouton vu de face : dessus blanc satiné légèrement bombé, grand arrondi chromé ──
// Repère : x à droite, y vers le bas, z vers l'observateur. Rayon du bouton = 1.
struct KnobFront
{
    float height = 0.55f;   // hauteur du bouton
    float fillet = 0.30f;   // rayon de l'arrondi chromé du haut
    float dome   = 0.05f;   // bombé du dessus
    float extent = 1.55f;   // demi-largeur de l'image (en rayons)
    float topRadius() const { return 1.0f - fillet; }   // fin de la partie plate (satinée)
};

inline void renderKnobFront (float diameterPx, const KnobFront& k, std::vector<float>& rgba, int& S)
{
    const float R = diameterPx * 0.5f;
    S = (int) std::ceil (2.0f * k.extent * R);
    rgba.assign ((size_t) S * (size_t) S * 4, 0.0f);

    auto sdf = [&] (V3 p)
    {
        const float r2 = std::min (1.0f, p.x * p.x + p.y * p.y);
        V3 q = p;
        q.z -= k.dome * (1.0f - r2);   // dessus bombé
        return sdCyl (q, 1.0f, -0.3f, k.height, k.fillet);
    };

    const V3 vd = v3 (0, 0, -1);   // regard de face
    const V3 Ld = norm (v3 (-0.50f, -0.62f, 0.60f));

    // environnement de studio pour le chrome : boîte à lumière en haut à gauche, bande sombre,
    // reflet clair de la façade en aluminium aux angles rasants
    const V3 key  = norm (v3 (-0.55f, -0.62f, 0.56f));
    const V3 fill = norm (v3 ( 0.70f, -0.45f, 0.55f));
    const V3 low  = norm (v3 ( 0.35f,  0.80f, 0.45f));
    // environnement de studio très contrasté (chrome) : selon l'élévation du reflet on voit
    // le plafond gris, une bande noire (murs sombres), une bande de lumière blanche (boîtes à lumière)
    // puis la façade grise ; le tout plus clair côté haut-gauche que côté bas-droit
    auto chromeEnv = [&] (V3 r)
    {
        const float el  = r.z;                                              // 1 = vers l'observateur
        const float dir = 0.5f - 0.5f * (r.x * 0.62f + r.y * 0.78f);        // 1 vers le haut-gauche
        const float d = std::pow (dir, 1.4f);
        float e = 0.0f;
        e += 0.55f * smooth (0.84f, 0.92f, el);                                         // reflet de face : gris
        const float sh = (dir - 0.5f) * 0.30f;                                          // la bande blanche s'élargit en haut à gauche
        e += (0.25f + 1.30f * d) * smooth (0.32f - sh, 0.42f - sh, el) * (1.0f - smooth (0.66f + sh * 0.5f, 0.74f + sh * 0.5f, el)); // bande blanche
        e += (0.12f + 0.62f * d) * (1.0f - smooth (-0.10f, 0.02f, el));                 // façade grise aux angles rasants
        const V3 dr = norm (v3 (0.55f, 0.75f, 0.35f));
        e *= 1.0f - 0.55f * std::exp (-(1.0f - dot (r, dr)) * 3.0f);                    // grand reflet sombre en bas à droite
        // entre ces zones : bandes noires (murs du studio)
        e += 0.04f;
        e += 2.2f * std::exp (-(1.0f - dot (r, key)) * 26.0f);             // point de brillance blanc
        e += 0.5f * std::exp (-(1.0f - dot (r, fill)) * 14.0f) * 0.6f;     // petit contre-jour à droite
        return e;
    };

    std::vector<float> rings (600);
    {
        Rng rnd (4242);
        float prev = 0.0f;
        for (auto& r : rings) { prev = prev * 0.5f + (rnd.next() - 0.5f); r = prev; }
    }

    // ombre portée : décalée vers le bas à droite, d'autant plus que le bouton est haut
    const float shX = -Ld.x / Ld.z * k.height * 0.75f;
    const float shY = -Ld.y / Ld.z * k.height * 0.75f;

    constexpr int SS = 3;
    for (int py = 0; py < S; ++py)
    {
        for (int px = 0; px < S; ++px)
        {
            float aR = 0, aG = 0, aB = 0, aA = 0;

            for (int j = 0; j < SS; ++j)
            for (int i = 0; i < SS; ++i)
            {
                const float sx = ((float) px + ((float) i + 0.5f) / SS - (float) S * 0.5f) / R;
                const float sy = ((float) py + ((float) j + 0.5f) / SS - (float) S * 0.5f) / R;
                const float rr = std::sqrt (sx * sx + sy * sy);

                if (rr > 1.0f)
                {
                    const float ds = std::sqrt ((sx - shX) * (sx - shX) + (sy - shY) * (sy - shY));
                    float sh = 0.55f * (1.0f - smooth (0.72f, 1.50f, ds));
                    const float ao = 0.50f * (1.0f - smooth (1.0f, 1.16f, rr));
                    const float edge = std::max (std::fabs (sx), std::fabs (sy)) / k.extent;
                    sh *= 1.0f - smooth (0.80f, 0.98f, edge);
                    aA += 1.0f - (1.0f - sh) * (1.0f - ao);
                    continue;
                }

                // intersection : descente le long du rayon (de face)
                V3 o = v3 (sx, sy, 2.0f);
                float t = 0.0f;
                bool hit = false;
                for (int it = 0; it < 80 && t < 3.0f; ++it)
                {
                    const float d = sdf (o + vd * t);
                    if (d < 0.0006f) { hit = true; break; }
                    t += d * 0.9f;
                }
                if (! hit) t = 2.0f;   // paroi verticale exacte au bord : on prend le pied

                const V3 p = o + vd * t;
                const float e = 0.0015f;
                const V3 n = norm (v3 (sdf (p + v3 (e, 0, 0)) - sdf (p - v3 (e, 0, 0)),
                                       sdf (p + v3 (0, e, 0)) - sdf (p - v3 (0, e, 0)),
                                       sdf (p + v3 (0, 0, e)) - sdf (p - v3 (0, 0, e))));

                // reflet (anisotrope léger le long des sillons circulaires)
                const V3 T = norm (v3 (-p.y, p.x, 0.0f));
                float refl = 0.0f;
                for (int q = -2; q <= 2; ++q)
                {
                    const V3 nn = norm (n + T * ((float) q * 0.015f));
                    const V3 r = vd - nn * (2.0f * dot (vd, nn));
                    refl += chromeEnv (r);
                }
                refl /= 5.0f;

                const float diff = std::max (0.0f, dot (n, Ld));

                // dessus satiné blanc / arrondi chromé (transition douce)
                const float chromeAmt = smooth (0.995f, 0.93f, n.z);

                const float phi = std::atan2 (p.y, p.x);
                const float spun = std::pow (std::cos (phi - std::atan2 (Ld.y, Ld.x)) * std::cos (phi - std::atan2 (Ld.y, Ld.x)), 10.0f);
                float satin = 0.80f + 0.24f * diff + 0.06f * spun
                            + 0.018f * rings[(size_t) std::min (599.0f, rr * 520.0f)];
                satin -= 0.08f * (0.5f + 0.5f * (p.x + p.y) * 0.7071f) * smooth (0.1f, 0.7f, rr); // léger dégradé vers le bas droit

                const float chrome = refl;
                float L = satin + (chrome - satin) * chromeAmt;

                // arête basse du chrome assombrie (proche de la façade)
                L *= 0.78f + 0.22f * smooth (0.0f, 0.22f, p.z);

                if (L > 0.85f)   // compression douce des hautes lumières seulement
                    L = 0.85f + (L - 0.85f) / (1.0f + 2.5f * (L - 0.85f));
                aR += clamp01 (L * 0.965f);
                aG += clamp01 (L * 0.972f);
                aB += clamp01 (L * 0.985f);
                aA += 1.0f;
            }

            constexpr float n = (float) (SS * SS);
            float* out = &rgba[((size_t) py * (size_t) S + (size_t) px) * 4];
            const float a = aA / n;
            if (a > 0.0f)
            {
                out[0] = clamp01 (aR / n / a);
                out[1] = clamp01 (aG / n / a);
                out[2] = clamp01 (aB / n / a);
            }
            out[3] = clamp01 (a);
        }
    }
}


// ── Bouton carré lumineux en plastique (cadre noir brillant + verre biseauté) ──
// lensPx : côté du verre en pixels. col : couleur du verre (0..1). light : 0 = éteint, 1 = allumé.
// Sortie RGBA non prémultipliée ; le centre de l'image est le centre du verre.
inline float sdRoundRect (float x, float y, float hw, float hh, float r)
{
    const float qx = std::fabs (x) - hw + r, qy = std::fabs (y) - hh + r;
    const float ox = std::max (qx, 0.0f), oy = std::max (qy, 0.0f);
    return std::sqrt (ox * ox + oy * oy) + std::min (std::max (qx, qy), 0.0f) - r;
}

inline int lampImageSize (float lensPx) { return (int) std::ceil (lensPx * 1.95f); }

inline void renderLamp (float lensPx, float cr, float cg, float cb, float light,
                        std::vector<float>& rgba, int& S)
{
    S = lampImageSize (lensPx);
    rgba.assign ((size_t) S * (size_t) S * 4, 0.0f);

    const float k   = lensPx / 20.0f;           // unité : 1 = 1/20 du verre
    const float hl  = lensPx * 0.5f;            // demi-côté du verre
    const float fw  = 4.2f * k;                 // largeur du cadre
    const float hf  = hl + fw;                  // demi-côté extérieur du cadre
    const float c   = (float) S * 0.5f;

    const V3 Ld = norm (v3 (-0.45f, -0.70f, 0.75f));
    const V3 H  = norm (Ld + v3 (0, 0, 1));

    // couleur du verre : laiteux et pâle éteint, saturé et lumineux allumé
    const float lum = 0.30f * cr + 0.59f * cg + 0.11f * cb;
    auto mixc = [] (float a, float b, float t) { return a + (b - a) * t; };
    const float offR = mixc (lum, cr, 0.45f) * 0.55f + 0.30f;
    const float offG = mixc (lum, cg, 0.45f) * 0.55f + 0.30f;
    const float offB = mixc (lum, cb, 0.45f) * 0.55f + 0.30f;
    const float onR = mixc (offR, std::min (1.0f, cr * 1.10f), light);
    const float onG = mixc (offG, std::min (1.0f, cg * 1.10f), light);
    const float onB = mixc (offB, std::min (1.0f, cb * 1.10f), light);

    auto bevelNormal = [&] (float x, float y, float hw, float r, float d, float width, float maxTilt)
    {
        const float e = 0.05f;
        float gx = sdRoundRect (x + e, y, hw, hw, r) - sdRoundRect (x - e, y, hw, hw, r);
        float gy = sdRoundRect (x, y + e, hw, hw, r) - sdRoundRect (x, y - e, hw, hw, r);
        const float gl = std::sqrt (gx * gx + gy * gy) + 1e-6f;
        gx /= gl; gy /= gl;
        const float t = clamp01 (1.0f + d / width);   // 0 à l'intérieur, 1 au bord
        const float tilt = maxTilt * t * t;
        return v3 (gx * std::sin (tilt), gy * std::sin (tilt), std::cos (tilt));
    };

    constexpr int SS = 3;
    for (int py = 0; py < S; ++py)
    for (int px = 0; px < S; ++px)
    {
        float aR = 0, aG = 0, aB = 0, aA = 0;
        for (int j = 0; j < SS; ++j)
        for (int i = 0; i < SS; ++i)
        {
            const float x = (float) px + ((float) i + 0.5f) / SS - c;
            const float y = (float) py + ((float) j + 0.5f) / SS - c;

            const float dFrame = sdRoundRect (x, y, hf, hf, 3.6f * k);
            if (dFrame > 0.0f)
            {
                // ombre portée douce vers le bas à droite
                const float ds = sdRoundRect (x - 1.2f * k, y - 2.0f * k, hf, hf, 3.6f * k);
                aA += 0.42f * (1.0f - smooth (-0.5f * k, 3.2f * k, ds));
                continue;
            }

            const float dLens = sdRoundRect (x, y, hl, hl, 1.6f * k);
            float R_, G_, B_;

            if (dLens > 0.0f)
            {
                // cadre : plastique noir brillant
                const float dIn = dLens;                 // distance au verre
                V3 n = v3 (0, 0, 1);
                if (dFrame > -1.4f * k)                  // arête extérieure arrondie
                    n = bevelNormal (x, y, hf, 3.6f * k, dFrame, 1.4f * k, 1.1f);
                else if (dIn < 1.3f * k)                 // pente intérieure qui descend vers le verre
                {
                    const V3 o = bevelNormal (x, y, hl, 1.6f * k, -dIn, 1.3f * k, 0.9f);
                    n = v3 (-o.x, -o.y, o.z);
                }
                const float diff = std::max (0.0f, dot (n, Ld));
                const float spec = std::pow (std::max (0.0f, dot (n, H)), 60.0f);
                float L = 0.035f + 0.10f * diff + 0.85f * spec;
                if (dIn < 0.6f * k) L *= 0.25f;           // joint sombre autour du verre
                R_ = G_ = L; B_ = L * 1.05f;
            }
            else
            {
                // verre : biseau + face légèrement bombée
                const V3 n = bevelNormal (x, y, hl, 1.6f * k, dLens, 2.4f * k, 0.85f);
                const float diff = std::max (0.0f, dot (n, Ld));
                const float spec = std::pow (std::max (0.0f, dot (n, H)), 45.0f);

                const float shade = 0.72f + 0.38f * diff;
                R_ = onR * shade;  G_ = onG * shade;  B_ = onB * shade;

                // lumière intérieure : point chaud au centre quand c'est allumé
                const float rr = std::sqrt (x * x + y * y) / hl;
                const float hot = light * 0.55f * std::exp (-rr * rr * 1.6f);
                R_ += hot;  G_ += hot;  B_ += hot;

                // brillance du plastique : reflet doux sur la moitié haute, reflet net sur le biseau
                const float gloss = 0.20f * (1.0f - smooth (-0.55f * hl, 0.05f * hl, y)) * smooth (-hl, -0.75f * hl, y + 0.0f)
                                  * (1.0f - smooth (-1.8f * k, 0.0f, dLens + 0.0f) * 0.0f);
                const float edge  = 0.95f * spec;
                R_ += gloss + edge;  G_ += gloss + edge;  B_ += gloss + edge;

                // l'intérieur du biseau du bas reste plus sombre (épaisseur du plastique)
                if (dLens > -2.4f * k && n.y > 0.2f)
                {
                    const float dk = 0.82f;
                    R_ *= dk; G_ *= dk; B_ *= dk;
                }
            }

            aR += clamp01 (R_);  aG += clamp01 (G_);  aB += clamp01 (B_);  aA += 1.0f;
        }

        constexpr float n = (float) (SS * SS);
        float* out = &rgba[((size_t) py * (size_t) S + (size_t) px) * 4];
        const float a = aA / n;
        if (a > 0.0f)
        {
            out[0] = clamp01 (aR / n / a);
            out[1] = clamp01 (aG / n / a);
            out[2] = clamp01 (aB / n / a);
        }
        out[3] = clamp01 (a);
    }
}

} // namespace metal
