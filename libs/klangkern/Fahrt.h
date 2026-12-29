#pragma once
#include "Pegelmessung.h"

// Analysis of a learned track and the gain curve ("Fahrt") made from it. Plain C++, no JUCE.
// All times in seconds, so that nothing moves when the sample rate changes.
namespace Pegel
{
    enum Art : std::uint8_t { artPause, artTon, artAtmer, artSLaut, artUngelernt = 255 };
    struct Bereich { int von = 0, bis = 0; double sek() const { return (bis - von) / (double) proSekunde; } };

    struct Analyse                               // one entry per 10 ms
    {
        std::vector<float> pegel;                // dB, the louder channel, with the measuring filters
        std::vector<float> oben;                 // dB without the range below 200 Hz (rumble is no singing)
        std::vector<float> spitze;               // dB, raw
        std::vector<float> hz, ton, tiefAnteil;  // tiefAnteil: dB of the range below 200 Hz against everything
        std::vector<std::uint8_t> art;
        std::vector<Bereich> klaenge, atmer, slaute, luecken;
        std::vector<int> einsaetze;
        double rauschen = -120, laut = -120;     // of `oben`
        double schwelle = -60;                   // above: somebody plays
        bool bassartig = false, gueltig = false;
        double tiefsterTon = 0;                  // Hz, 0 = unknown
    };
    Analyse analysiere (const Lerner&, bool lautererKanal, double atmerEmpfindlichkeit = 0.5);

    struct Korrektur { double von = 0, bis = 0; double db = 0; bool gewollt = false; };          // made by hand
    struct Songteil  { double ab = 0; int art = 0; double db = 0; };                                // ends where the next one starts
    enum SongteilArt { teilFrei, teilIntro, teilStrophe, teilPreChorus, teilRefrain, teilBridge, teilSolo, teilOutro };

    struct FahrtVorgaben
    {
        double spanne = 6, hoch = 6, runter = 6;       // dB
        double zeitebene = 1.5;                         // s: word 0.4, phrase 1.5, line 4
        double hochZeit = 0.15, runterZeit = 0.15;      // s, 0 = instant
        double dynamik = 1, staerke = 1, weich = 2, schutz = -50;
        bool toene = true;
        bool ohneAusgleich = false;
        double anteil = 0.1;                            // share of the loudest time that decides about the level, as in the measuring
        double atmerDb = 0;                             // 0 .. -60, below = off
        double stilleDb = -100, stilleSchwelle = 0;     // threshold >= 0 = learned from the noise
        double kuerzeste = 0.5, schliessen = 0.2, oeffnen = 0.01, vorlauf = 0.02, nachlauf = 0.15, abstand = 4;
        std::vector<Korrektur> hand;
        std::vector<Songteil> teile;
        std::vector<float> musik; double musikStaerke = 0, musikGrenze = 3;   // loudness of the other tracks, dB per second of the song
        double bassHz = 200, bass = 0;                                // 0..1: less bass where the singer was closer to the microphone
        std::vector<double> offenLassen;                // pauses the user wants to keep, by a time inside them
    };

    struct Knoten { double t; double w; };              // between two nodes a half cosine
    struct Einheit { double von, bis; float pegel, ride, hand, musik; bool gewollt, gebunden; };

    struct Vergleich { static constexpr int proSek = 20; };   // blocks of 50 ms

    // Immutable after it was made. The audio thread only reads.
    struct Fahrt
    {
        std::vector<Knoten> ride, hand;                 // dB. Two lists: the ride can be switched off alone
        std::vector<Knoten> pausen, atmer;              // factor 0..1
        std::vector<Knoten> bass;                       // dB <= 0, only for the range below the shelf frequency
        std::vector<float> soll;                        // learned peak of every 50 ms in dB, > 100 = never learned
        double laut = -200;                             // peak level of the loud parts, for the comparison
        std::vector<Einheit> einheiten;                 // for the picture
        std::vector<Bereich> stumm;                     // muted pauses, for the picture
        double ausgleich = 0;                           // dB, contained in the ride: the loud parts stay as loud as without it
        double instantMs = 0;                           // the shortest clean change
        bool leer() const { return ride.empty() && hand.empty() && pausen.empty() && atmer.empty(); }
    };

    // Reads a list at any time. Playing forward costs nothing, jumps are searched.
    struct Leser
    {
        size_t i = 0;
        double operator() (const std::vector<Knoten>& k, double t, double sonst) noexcept
        {
            if (k.empty()) return sonst;
            if (i >= k.size() || k[i].t > t || (i + 4 < k.size() && k[i + 4].t <= t))
            {
                size_t a = 0, b = k.size();
                while (b - a > 1) { const auto m = (a + b) / 2; if (k[m].t <= t) a = m; else b = m; }
                i = a;
            }
            while (i + 1 < k.size() && k[i + 1].t <= t) ++i;
            const auto& a = k[i];
            if (t <= a.t || i + 1 >= k.size()) return a.w;
            const auto& b = k[i + 1];
            if (! (a.w < b.w) && ! (a.w > b.w)) return a.w;
            return a.w + (b.w - a.w) * (0.5 - 0.5 * std::cos (3.14159265358979323846 * (t - a.t) / (b.t - a.t)));
        }
        // after a read at t: until when does the value stay exactly the same?
        double gleichBis (const std::vector<Knoten>& k, double t) const noexcept
        {
            if (k.empty() || i + 1 >= k.size()) return 1.0e300;
            if (t < k[i].t) return k[i].t;
            return k[i].w < k[i + 1].w || k[i].w > k[i + 1].w ? t : k[i + 1].t;
        }
    };
    Fahrt berechne (const Analyse&, const FahrtVorgaben&);
    void setzeVergleich (Fahrt&, const Lerner&);         // compare with other points than the ones the curve is made of

    // How much a compressor behind the plugin would move, 5 % to 95 % of the units, in dB
    struct Kompressor { double schwelle = -18, ratio = 4, knie = 0; };
    double reduktion (const Kompressor&, double pegel);
    struct Schwankung { double vorher = 0, nachher = 0, mittel = 0; };
    Schwankung schwankung (const Fahrt&, const Kompressor&, double gain, bool mitRide);
}
