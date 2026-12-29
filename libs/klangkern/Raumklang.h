#pragma once
#include <array>
#include <vector>

// Late reverberation of a room, computed offline as a stereo impulse response. Plain C++, no JUCE.
// Early reflections are NOT part of it (they belong to the tracks); this is the diffuse field with
// a gentle build-up until the mixing time (about sqrt (V) milliseconds).
//   - sparse echoes whose density grows with t^2, turning into Gaussian noise
//   - decay continuous in frequency: Eyring with interpolated absorption + ISO 9613-1 air
//   - channel coherence of a diffuse field at two close points: high in the bass, about 0 above 600 Hz
//   - computed at 48 kHz and band-limited to about 20 kHz, then resampled: the same
//     realisation at every sample rate
// Deterministic, no global state, allocates memory: call it on a background thread.
namespace Klangkern::Raumklang
{
    constexpr int baender = 9;                       // octave bands 62.5 Hz .. 16 kHz
    constexpr std::array<double, baender> mitten { 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };

    struct Raum
    {
        double breite = 15, tiefe = 12, hoehe = 5;   // metres
        std::array<double, baender> alpha { 0.11, 0.12, 0.13, 0.14, 0.15, 0.20, 0.25, 0.27, 0.28 };
    };

    struct Antwort
    {
        std::vector<double> l, r;                    // energy per channel = 1
        // RT60 in seconds an octave-band T30 measurement should give (target). The band around
        // 16 kHz holds very different decays, so this is not the formula at the centre.
        std::array<double, baender> nachhall {};
        std::array<double, baender> nachhallMitte {}; // Eyring + air exactly at the centre frequency
        double mischzeit = 0;                         // end of the build-up in seconds
        // Energy 1 with a fixed 20 kHz bandwidth means: twice the sample rate = +3 dB louder
        // reverb. Multiply the convolved signal by this for the same loudness at every rate
        // (1 at 48 kHz). Scaling the response is useless if the convolver normalises it again.
        double lautheitsAusgleich = 1;
    };

    // absorption at 125 Hz / 1 kHz / 4 kHz to octave bands (monotone in between, flattening outside)
    std::array<double, baender> absorptionAusDrei (double tief, double mitte, double hoch);
    Raum raumAusDrei (double breite, double tiefe, double hoehe, double alphaTief, double alphaMitte, double alphaHoch);

    // Eyring with air (20 degC, 50 % humidity) at any frequency, 0.1 .. 30 s
    double nachhallzeit (const Raum&, double hz);
    double kohaerenz (double hz);                    // target coherence between left and right

    Antwort berechne (const Raum&, double samplerate, double maxSekunden = 8.0);
}
