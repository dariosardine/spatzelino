// Measures raw stereo float 48 kHz from the standard input and prints only numbers: loudness, dynamics, energy and width per band.
#include "messkern/Auswertung.h"
#include <cstdio>
using namespace Mess;
int main()
{
    Messwerk m; m.vorbereiten (48000); { const std::lock_guard l (m.schloss); m.wirdGezeigt = false; } Stueck s; static float b[512]; std::int64_t p = 0; s.laeuft = true;
    for (;;) { const auto n = (int) std::fread (b, 8, 256, stdin); if (n <= 0) break; s.n = n; s.pos = p; for (int i = 0; i < n; ++i) { s.x[0][i] = b[2 * i]; s.x[1][i] = b[2 * i + 1]; } m.verarbeite (s); p += n; }
    const auto w = werteAus (m.song, 0, m.song.size()); const auto k = klangbild (m.song, 0, m.song.size()); if (! k.da) return 1;
    std::printf ("%.2f %.2f %.2f %.2f %.3f %.1f", w.i, w.lra, w.plr, w.spitze(), w.breite, w.sekunden); for (float x : k.mittel) std::printf (" %.2f", (double) x); for (float x : k.breite) std::printf (" %.3f", (double) x); std::printf ("\n");
}
