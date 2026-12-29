// Standalone tests of the convolution engine, no JUCE:
//   g++ -std=c++20 -O2 -pthread -I libs/klangkern tests/FaltungTests.cpp libs/klangkern/Faltung.cpp -o faltung
//   ./faltung          all tests and CPU figures
//   ./faltung faeden   only the two thread test (build with -fsanitize=thread)
#include "Faltung.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <string>
#include <thread>
#include <vector>
#if defined(__linux__)
 #include <time.h>
#endif

using Klangkern::Faltung::Faltung;
using Klangkern::Faltung::Hall;

#if defined(__SANITIZE_THREAD__)
 static thread_local bool zaehlen = false;
 static long anforderungen = 0;
#else
static thread_local bool zaehlen = false;
static long anforderungen = 0;      // new and delete calls while counting

static void* hole (std::size_t n)
{
    if (zaehlen) ++anforderungen;
    if (void* p = std::malloc (n != 0 ? n : 1)) return p;
    throw std::bad_alloc();
}
static void gib (void* p) noexcept { if (zaehlen && p != nullptr) ++anforderungen; std::free (p); }
void* operator new (std::size_t n)                  { return hole (n); }
void* operator new[] (std::size_t n)                { return hole (n); }
void operator delete (void* p) noexcept             { gib (p); }
void operator delete[] (void* p) noexcept           { gib (p); }
void operator delete (void* p, std::size_t) noexcept   { gib (p); }
void operator delete[] (void* p, std::size_t) noexcept { gib (p); }
#endif

namespace
{
    using Werte = std::vector<double>;
    int fehler = 0;

    void pruefe (bool gut, const std::string& was)
    {
        if (! gut) { ++fehler; std::printf ("FAILED: %s\n", was.c_str()); }
    }

    Werte rauschen (int n, unsigned saat, double abklingen = 0)
    {
        std::mt19937_64 z (saat);
        std::uniform_real_distribution<double> u (-1.0, 1.0);
        Werte w ((size_t) n);
        for (int i = 0; i < n; ++i) w[(size_t) i] = u (z) * std::exp (-abklingen * i / n);
        return w;
    }

    // block = 0: random sizes
    template <typename Geraet>
    void lauf (Geraet& g, const Werte& l, const Werte& r, Werte& al, Werte& ar, int block, bool amPlatz = false)
    {
        std::mt19937 z (77);
        const int n = (int) l.size();
        al = amPlatz ? l : Werte ((size_t) n);
        ar = amPlatz ? r : Werte ((size_t) n);
        for (int i = 0; i < n;)
        {
            int m = block > 0 ? block : 1 + (int) (z() % (z() % 4 == 0 ? 5000u : 200u));
            m = std::min (m, n - i);
            g.rechne ((amPlatz ? al.data() : l.data()) + i, (amPlatz ? ar.data() : r.data()) + i, al.data() + i, ar.data() + i, m);
            i += m;
        }
    }

    bool gleich (const Werte& a, const Werte& b)
    {
        return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (double)) == 0;
    }

    double direkt (const Werte& h, const Werte& x, int n)     // Kahan sum in long double
    {
        long double s = 0, c = 0;
        const int bis = std::min (n, (int) h.size() - 1);
        for (int j = 0; j <= bis; ++j)
        {
            const long double y = (long double) h[(size_t) j] * x[(size_t) (n - j)] - c;
            const long double t = s + y;
            c = (t - s) - y;
            s = t;
        }
        return (double) s;
    }

    void genauigkeit()
    {
        std::printf ("accuracy against direct convolution (dB relative to output RMS)\n");
        for (int laenge : { 1, 63, 64, 65, 500, 1024, 1025, 5000, 8192, 70000, 200000 })
        {
            const Werte hl = rauschen (laenge, 1, 4), hr = rauschen (laenge, 2, 4);
            const int n = laenge + (laenge > 60000 ? 100000 : 20000);
            const Werte l = rauschen (n, 3), r = rauschen (n, 4);
            auto f = Faltung::baue (hl.data(), hr.data(), laenge);
            Werte al, ar;
            lauf (*f, l, r, al, ar, 0);

            std::mt19937 z (5);
            const bool alle = laenge <= 1025;
            const int proben = alle ? n : 700;
            double groesst = 0, quadrat = 0;
            for (int p = 0; p < proben; ++p)
            {
                const int i = alle ? p : (int) (z() % (unsigned) n);
                for (int c = 0; c < 2; ++c)
                {
                    const double soll = c == 0 ? direkt (hl, l, i) : direkt (hr, r, i);
                    groesst = std::max (groesst, std::abs ((c == 0 ? al : ar)[(size_t) i] - soll));
                    quadrat += soll * soll;
                }
            }
            const double rms = std::sqrt (quadrat / (2.0 * proben));
            const double db = 20 * std::log10 (groesst / rms + 1e-30);
            std::printf ("  IR %6d: worst sample error %.1f dB\n", laenge, db);
            pruefe (db < -250, "accuracy, IR " + std::to_string (laenge));
        }
    }

    void bloecke()
    {
        for (int laenge : { 1, 65, 1025, 8193, 200000 })
        {
            const Werte hl = rauschen (laenge, 11, 3), hr = rauschen (laenge, 12, 3);
            const int n = laenge + 70000;
            const Werte l = rauschen (n, 13), r = rauschen (n, 14);
            auto f = Faltung::baue (hl.data(), hr.data(), laenge);
            Werte sl, sr, al, ar;
            lauf (*f, l, r, sl, sr, 512);
            for (int block : { 1, 7, 64, 128, 333, 1024, 0 })
            {
                f->leeren();                       // also proves that leeren() removes every trace
                lauf (*f, l, r, al, ar, block);
                pruefe (gleich (al, sl) && gleich (ar, sr), "bit identical, IR " + std::to_string (laenge) + " block " + std::to_string (block));
            }
            f->leeren();
            lauf (*f, l, r, al, ar, 0, true);
            pruefe (gleich (al, sl) && gleich (ar, sr), "in place, IR " + std::to_string (laenge));
        }
        std::printf ("block size independence, leeren(), in place: done\n");
    }

    void impuls()
    {
        for (int laenge : { 1, 64, 65, 3000, 70000 })
        {
            const Werte hl = rauschen (laenge, 21, 2), hr = rauschen (laenge, 22, 2);
            Werte x ((size_t) laenge + 100, 0.0), al, ar;
            x[0] = 1;
            auto f = Faltung::baue (hl.data(), hr.data(), laenge);
            pruefe (f->laenge() == laenge, "laenge");
            lauf (*f, x, x, al, ar, 96);
            double groesst = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const bool in = i < (size_t) laenge;
                groesst = std::max (groesst, std::abs (al[i] - (in ? hl[i] : 0.0)));
                groesst = std::max (groesst, std::abs (ar[i] - (in ? hr[i] : 0.0)));
            }
            pruefe (groesst < 1e-13 && al[0] == hl[0] && ar[0] == hr[0], "impulse, IR " + std::to_string (laenge));
        }
        pruefe (Faltung::baue (nullptr, nullptr, 5) == nullptr, "baue without data");
        std::printf ("impulse at sample 0: done\n");
    }

    void hall()
    {
        constexpr int blende = 1000, n = 60000;
        const Werte h1 = rauschen (9000, 31, 3), h2 = rauschen (70000, 32, 3), h3 = rauschen (300, 33, 3);
        const Werte l = rauschen (n, 34), r = rauschen (n, 35);
        auto baue = [] (const Werte& h) { return Faltung::baue (h.data(), h.data(), (int) h.size()); };

        auto verlauf = [&] (int block, Werte& al, Werte& ar)
        {
            Hall h;
            h.vorbereiten (48000, block, blende);
            al.assign (n, 7.0); ar.assign (n, 7.0);
            auto stueck = [&] (int von, int bis)
            {
                for (int i = von; i < bis;)
                {
                    const int m = std::min (block, bis - i);
                    zaehlen = true;
                    h.rechne (l.data() + i, r.data() + i, al.data() + i, ar.data() + i, m);
                    zaehlen = false;
                    i += m;
                }
            };
            stueck (0, 3000);
            pruefe (! h.aktiv() && h.laenge() == 0, "not active before loading");
            h.setze (baue (h1));
            stueck (3000, 20000);
            pruefe (h.aktiv() && h.laenge() == 9000, "active");
            h.setze (baue (h2));
            stueck (20000, 20400);                 // inside the fade
            h.setze (baue (h3));                   // waits, replaced by the next one
            h.setze (baue (h1));
            h.aufraeumen();
            stueck (20400, n);
            pruefe (h.laenge() == 9000, "last one taken over");
            h.aufraeumen();
            zaehlen = true;
            h.leeren();
            zaehlen = false;
        };

        Werte al, ar, bl, br;
        verlauf (64, al, ar);
        verlauf (1, bl, br);
        pruefe (gleich (al, bl) && gleich (ar, br), "Hall independent of block size");
        verlauf (500, bl, br);                     // all switching points are multiples of 100
        pruefe (gleich (al, bl) && gleich (ar, br), "Hall independent of block size 500");

        // expected: separate convolvers, started at the switching points, mixed linearly
        Werte sl (n, 0.0), sr (n, 0.0);
        auto teil = [&] (const Werte& h, int ab, int einAb, int ausAb)
        {
            auto f = baue (h);
            const Werte xl (l.begin() + ab, l.end()), xr (r.begin() + ab, r.end());
            Werte yl, yr;
            lauf (*f, xl, xr, yl, yr, 128);
            for (int i = ab; i < n; ++i)
            {
                double g = std::clamp ((double) (i - einAb) / blende, 0.0, 1.0);
                if (ausAb >= 0) g -= std::clamp ((double) (i - ausAb) / blende, 0.0, 1.0);
                sl[(size_t) i] += g * yl[(size_t) (i - ab)];
                sr[(size_t) i] += g * yr[(size_t) (i - ab)];
            }
        };
        teil (h1, 3000, 3000, 20000);
        teil (h2, 20000, 20000, 21000);
        teil (h1, 21000, 21000, -1);

        double groesst = 0;
        bool endlich = true;
        for (int i = 0; i < n; ++i)
        {
            endlich = endlich && std::isfinite (al[(size_t) i]) && std::isfinite (ar[(size_t) i]);
            groesst = std::max ({ groesst, std::abs (al[(size_t) i] - sl[(size_t) i]), std::abs (ar[(size_t) i] - sr[(size_t) i]) });
        }
        pruefe (endlich, "no NaN while swapping");
        pruefe (groesst < 1e-10, "cross fades, error " + std::to_string (groesst));
        pruefe (std::all_of (al.begin(), al.begin() + 3001, [] (double v) { return v == 0; }), "silence, then fade from zero");

        // retired filters pile up when nobody cleans: no allocation or free on the audio path, later swaps wait
        Hall h;
        h.vorbereiten (48000, 128);
        Werte yl (128), yr (128);
        for (int i = 0; i < 30; ++i)
        {
            h.setze (baue (h3));
            if (i == 0) h.aufraeumen();
            zaehlen = true;
            for (int k = 0; k < 40; ++k) h.rechne (l.data(), r.data(), yl.data(), yr.data(), 128);
            zaehlen = false;
        }
        pruefe (anforderungen == 0, "allocations on the audio path: " + std::to_string (anforderungen));
        std::printf ("Hall, cross fades, allocation check (%ld calls of new/delete): done\n", anforderungen);
    }

    double fadenUhr()
    {
       #if defined(__linux__)
        timespec t {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
        return 1e6 * (double) t.tv_sec + 1e-3 * (double) t.tv_nsec;
       #else
        return std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now().time_since_epoch()).count();
       #endif
    }

    void last (double rate, double sekunden, int block, double dauer)
    {
        const int laenge = (int) (rate * sekunden);
        const Werte hl = rauschen (laenge, 41, 7), hr = rauschen (laenge, 42, 7);
        auto f = Faltung::baue (hl.data(), hr.data(), laenge);
        const Werte l = rauschen (65536, 43), r = rauschen (65536, 44);
        Werte al ((size_t) block), ar ((size_t) block);
        const int zahl = (int) (dauer * rate) / block;
        Werte wand ((size_t) zahl), cpu ((size_t) zahl);
        for (int i = 0; i < zahl; ++i)
        {
            const size_t ab = (size_t) ((long long) i * block % (65536 - block));
            const auto t0 = std::chrono::steady_clock::now();
            const double c0 = fadenUhr();
            f->rechne (l.data() + ab, r.data() + ab, al.data(), ar.data(), block);
            cpu[(size_t) i] = fadenUhr() - c0;
            wand[(size_t) i] = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
        }
        double summe = 0;
        for (double v : cpu) summe += v;
        std::sort (wand.begin(), wand.end());
        std::sort (cpu.begin(), cpu.end());
        const double anteil = summe / (1e6 * zahl * block / rate) * 100;
        std::printf ("CPU %3.0f kHz, %.0f s IR, block %d: average %.2f %%, block median %.0f us, 99.9 %% %.0f us, worst %.0f us (wall %.0f us), budget %.0f us\n",
                     rate / 1000, sekunden, block, anteil, cpu[cpu.size() / 2], cpu[cpu.size() * 999 / 1000],
                     cpu.back(), wand.back(), 1e6 * block / rate);
    }

    void faeden()
    {
        Hall h;
        h.vorbereiten (48000, 128, 500);
        std::atomic<bool> fertig { false };
        std::thread lader ([&]
        {
            std::mt19937 z (9);
            for (int i = 0; i < 300; ++i)
            {
                const int laenge = 1 + (int) (z() % 20000);
                const Werte ir = rauschen (laenge, (unsigned) i, 3);
                h.setze (Faltung::baue (ir.data(), ir.data(), laenge));
                if (i % 3 == 0) h.aufraeumen();
                (void) h.aktiv(); (void) h.laenge();
                std::this_thread::sleep_for (std::chrono::microseconds (z() % 3000));
            }
            fertig = true;
        });
        const Werte l = rauschen (128, 1), r = rauschen (128, 2);
        Werte al (128), ar (128);
        bool endlich = true;
        long bloeckeZahl = 0;
        while (! fertig)
        {
            h.rechne (l.data(), r.data(), al.data(), ar.data(), 128);
            for (double v : al) endlich = endlich && std::isfinite (v);
            if (++bloeckeZahl % 1000 == 0) h.leeren();
        }
        lader.join();
        pruefe (endlich, "finite in the thread test");
        std::printf ("thread test: %ld blocks, done\n", bloeckeZahl);
    }
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "faeden") faeden();
    else if (argc > 1 && std::string (argv[1]) == "last")
    {
        last (48000, 6, 128, 120);
        last (192000, 8, 128, 30);
    }
    else
    {
        impuls();
        genauigkeit();
        bloecke();
        hall();
        faeden();
        last (48000, 6, 128, 60);
        last (192000, 8, 128, 20);
    }
    std::printf (fehler == 0 ? "ALL PASSED\n" : "%d FAILURES\n", fehler);
    return fehler == 0 ? 0 : 1;
}
