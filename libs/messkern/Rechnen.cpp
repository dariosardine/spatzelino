#include "Rechnen.h"
namespace Mess
{
Bq kStufe1 (double rate)
{
    const double f = 1681.974450955533, g = 3.999843853973347, Q = 0.7071752369554196;
    const double k = std::tan (pi * std::min (f, rate * 0.45) / rate), vh = std::pow (10.0, g / 20), vb = std::pow (vh, 0.4996667741545416), a0 = 1 + k / Q + k * k;
    Bq q; q.b0 = (vh + vb * k / Q + k * k) / a0; q.b1 = 2 * (k * k - vh) / a0; q.b2 = (vh - vb * k / Q + k * k) / a0;
    q.a1 = 2 * (k * k - 1) / a0; q.a2 = (1 - k / Q + k * k) / a0; return q;
}
Bq kStufe2 (double rate)
{
    const double f = 38.13547087602444, Q = 0.5003270373238773, k = std::tan (pi * f / rate), a0 = 1 + k / Q + k * k;
    Bq q; q.b0 = 1; q.b1 = -2; q.b2 = 1; q.a1 = 2 * (k * k - 1) / a0; q.a2 = (1 - k / Q + k * k) / a0; return q;
}
Bq hochpass (double f, double rate)
{
    const double k = std::tan (pi * std::min (f, rate * 0.45) / rate), n = 1 / (1 + std::sqrt (2.0) * k + k * k);
    Bq q; q.b0 = n; q.b1 = -2 * n; q.b2 = n; q.a1 = 2 * (k * k - 1) * n; q.a2 = (1 - std::sqrt (2.0) * k + k * k) * n; return q;
}
Bq tiefpass (double f, double rate)
{
    const double k = std::tan (pi * std::min (f, rate * 0.45) / rate), n = 1 / (1 + std::sqrt (2.0) * k + k * k);
    Bq q; q.b0 = k * k * n; q.b1 = 2 * q.b0; q.b2 = q.b0; q.a1 = 2 * (k * k - 1) * n; q.a2 = (1 - std::sqrt (2.0) * k + k * k) * n; return q;
}

Fft::Fft (int g) : n (g), um ((size_t) g)
{
    int bits = 0; while ((1 << bits) < n) ++bits;
    for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i >> b & 1) r |= 1 << (bits - 1 - b); um[(size_t) i] = r; }
    for (int h = 1; h < n; h *= 2) for (int k = 0; k < h; ++k) { wr.push_back (std::cos (pi * k / h)); wi.push_back (-std::sin (pi * k / h)); }     // one row per stage: goes through memory in order
}
void Fft::rechne (double* re, double* im) const noexcept
{
    for (int i = 0; i < n; ++i) if (const int j = um[(size_t) i]; j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    const double* cr = wr.data(); const double* ci = wi.data();
    for (int h = 1; h < n; h *= 2)
    {
        for (int s = 0; s < n; s += 2 * h)
        {
            double* __restrict ar = re + s; double* __restrict ai = im + s; double* __restrict br = re + s + h; double* __restrict bi = im + s + h; const double* __restrict wR = cr; const double* __restrict wI = ci;
            for (int k = 0; k < h; ++k)
            {
                const double tr = br[k] * wR[k] - bi[k] * wI[k], ti = br[k] * wI[k] + bi[k] * wR[k];
                br[k] = ar[k] - tr; bi[k] = ai[k] - ti; ar[k] += tr; ai[k] += ti;
            }
        }
        cr += h; ci += h;
    }
}

static double bessel (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= x / (2 * k); s += t * t; } return s; }
void TruePeak::vorbereiten (double rate)
{
    mal = std::max (1, (int) std::ceil (352800.0 / rate - 1e-6));
    h.assign ((size_t) (mal * laenge), 0); alt.assign ((size_t) (2 * laenge), 0); pos = 0; schranke = 1;
    const double beta = 8.0;
    for (int p = 0; p < mal; ++p)
    {
        double summe = 0, betrag = 0;
        for (int k = 0; k < laenge; ++k)
        {
            const double t = k - (laenge / 2 - 1) - (double) p / mal, w = t / (laenge / 2.0);
            const double v = (std::abs (t) < 1e-12 ? 1.0 : std::sin (pi * t) / (pi * t)) * (std::abs (w) < 1 ? bessel (beta * std::sqrt (1 - w * w)) / bessel (beta) : 0.0);
            h[(size_t) (p * laenge + k)] = (float) v; summe += v;
        }
        for (int k = 0; k < laenge; ++k) { auto& v = h[(size_t) (p * laenge + k)]; v = (float) (v / summe); betrag += std::abs (v); }
        schranke = std::max (schranke, (float) betrag);
    }
}
float TruePeak::block (const float* x, int n, float bisher) noexcept
{
    float m = bisher;
    for (int i = 0; i < n; ++i)
    {
        alt[(size_t) pos] = alt[(size_t) (pos + laenge)] = x[i];
        m = std::max (m, std::abs (x[i]));
        if (++pos == laenge) pos = 0;
        if (mal == 1) continue;
        // between the two samples in the middle. Most of the time the neighbours are far too small for a new maximum.
        const float* z = alt.data() + pos;                                // oldest first
        float nah = 0; for (int k = laenge / 2 - 6; k < laenge / 2 + 6; ++k) nah = std::max (nah, std::abs (z[k]));
        if (nah * schranke <= m) continue;
        for (int p = 1; p < mal; ++p)
        {
            const float* c = h.data() + p * laenge; float s = 0;
            for (int k = 0; k < laenge; ++k) s += c[k] * z[k];
            m = std::max (m, std::abs (s));
        }
    }
    return m;
}

Grundton yin (const float* x, int n, double rate, double minHz, double maxHz, double schwelle)
{
    const int gross = std::min (n / 2, (int) (rate / minHz) + 2), klein = std::max (2, (int) (rate / maxHz)), w = n - gross;
    if (gross <= klein + 2) return {};
    std::vector<double> d ((size_t) gross + 1); double summe = 0; int treffer = -1;
    double e = 0; for (int i = 0; i < n; ++i) e += (double) x[i] * x[i];
    if (e / n < 1e-9) return {};
    for (int t = 1; t <= gross; ++t)
    {
        double s = 0; for (int i = 0; i < w; ++i) { const double u = (double) x[i] - x[i + t]; s += u * u; }
        summe += s; d[(size_t) t] = summe > 0 ? s * t / summe : 1;        // difference against the mean of all shorter shifts (YIN, step 3)
        if (treffer >= 0 && d[(size_t) t] >= d[(size_t) t - 1]) { treffer = t - 1; break; }
        if (treffer < 0 && t >= klein && d[(size_t) t] < schwelle) treffer = t;
        else if (treffer >= 0) treffer = t;
    }
    if (treffer < 0) { treffer = klein; for (int t = klein; t < gross; ++t) if (d[(size_t) t] < d[(size_t) treffer]) treffer = t; }
    if (treffer <= 1 || treffer >= gross) return {};
    const double a = d[(size_t) treffer - 1], b = d[(size_t) treffer], c = treffer + 1 <= gross && d[(size_t) treffer + 1] > 0 ? d[(size_t) treffer + 1] : b, q = a - 2 * b + c;
    return { rate / (treffer + (q > 1e-12 ? std::clamp (0.5 * (a - c) / q, -0.5, 0.5) : 0.0)), std::clamp (1 - b, 0.0, 1.0) };
}
}
