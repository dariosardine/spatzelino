#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// What one plugin has learned about a track, readable by the other Spatzelino plugins (first of all
// the dynamics plugin). One small file per instance; it only informs and never changes sound.
// Data flows forward only: nobody writes into the file of somebody else.
namespace Spurdaten
{
    constexpr int fassung = 1;                   // raise with every change; readers skip what they do not know

    struct Bereich { float von = 0, bis = 0; };  // seconds of the song
    struct Teil { float ab = 0; int art = 0; };
    struct Daten
    {
        juce::String instanzId, kanalUid, spurname, instrument, genre;
        float ziel = -18, erlaubt = 6, gain = 0, rauschen = -200, laut = -200, tiefsterTon = 0;   // levels after the gain
        std::vector<std::int16_t> pegel;         // 100 per second, 0.01 dB, after gain and ride; -20000 = silence
        std::vector<Bereich> pausen, atmer, sLaute;
        std::vector<float> einsaetze;
        std::vector<Teil> teile;
    };
    juce::File ordner();
    bool schreibe (const Daten&);
    void loesche (const juce::String& instanzId);
    bool lies (const juce::File&, Daten&);
    std::vector<Daten> alle();                   // files older than a week are leftovers and get removed
}
