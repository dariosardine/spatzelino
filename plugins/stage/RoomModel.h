#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

// Physical room model shared by the early reflections (tracks) and the computed
// convolution reverb (Hall-Return).
//   - shoebox room W x D x H (metres), one wall material
//   - early reflections by the image-source method (Allen & Berkley 1979), all images up to
//     3rd order with a FIXED index per image: a moving source never re-orders the taps
//   - reverb time per band by Eyring with air absorption:
//       RT60 = 0.161 V / (-S ln(1 - alpha) + 4 m V)      (Kuttruff, Room Acoustics, 5th ed.)
//     Eyring instead of Sabine: Sabine overestimates RT60 in damped rooms (alpha > 0.2).
//   - air absorption 4m from ISO 9613-1 at 20 degC, 50 % relative humidity
// Bands: low ~125 Hz, mid ~1 kHz, high ~4 kHz (the range of standard absorption tables).
namespace RoomModel
{
    enum Material { wood = 0, stone, mixed, curtain, glass, concertHall, church, numMaterials };
    juce::StringArray materialNames();

    struct Absorption { double low, mid, high; };     // random-incidence alpha at 125 Hz, 1 kHz, 4 kHz
    Absorption absorption (int material);

    struct Room { float w = 15.0f, d = 12.0f, h = 5.0f; int material = mixed; };

    // Presets behind the room types: Studio, Club, Saal, Kirche (index 4 = custom)
    Room preset (int roomType);
    juce::StringArray roomTypeNames();

    // 4m (1/m) per band from ISO 9613-1 (20 degC, 50 % RH): 125 Hz, 1 kHz, 4 kHz
    double airFourM (int band);
    struct Rt60 { double low, mid, high; };
    Rt60 reverbTime (const Room&);

    constexpr float speedOfSound = 343.0f;   // m/s at 20 degC
    constexpr float listenerEarHeight = 1.2f; // m (seated listener)

    // all image sources with |nx| + |ny| + |nz| = 1..3: 6 + 18 + 38 = 62
    constexpr int maxReflections = 62;
    struct Reflection
    {
        double delayMs;    // after the direct sound
        double gain;       // pressure gain, energy-normalised over all reflections (0 = outside the window)
        double pan;        // -1 .. 1, same mapping as the direct sound (+/-90 deg = +/-100 %)
        double distanceM;  // total path length (for air absorption)
        int order;        // 1..3
    };
    struct Pattern
    {
        std::array<Reflection, maxReflections> refl {};
        int count = 0;
        double levelDb = 0.0;       // reflection energy of this room relative to the reference room (Club)
        double orderDistanceM[3] {}; // energy-weighted mean path length per order (m)
        double lowDbPerReflection = 0.0, highDbPerReflection = 0.0;   // material colour of ONE wall hit relative to 1 kHz
    };

    // pan -1..1 and distance in metres; listener at the front centre of the stage area
    // elevationDeg: source height seen from the listener (0 = ear height). The horizontal distance
    // shrinks with cos(e) and the source rises by dist * sin(e): floor / ceiling reflections change.
    // No memory allocation (safe on the audio thread).
    Pattern reflections (const Room&, double pan, double distanceMetres, double listenerX, double listenerY, double elevationDeg = 0.0);

    // computes the calibration constant (call once on a non-real-time thread, e.g. in prepareToPlay)
    void warmUp();

    // Stereo impulse response (decorrelated noise, Linkwitz-Riley band split, per-band decay)
    juce::AudioBuffer<double> synthesiseImpulse (const Room&, double sampleRate, double maxSeconds = 8.0);

    // Stage geometry, the same everywhere (sound, bird's eye, first person):
    //   listener 1.5 m in front of the wall behind him, ear height 1.2 m
    //   pan -100 .. +100 %  = azimuth -90 .. +90 deg (a semicircle in front of the listener)
    //   distance 0 .. 100 % = 1 m .. maxSourceDistance metres (linear)
    constexpr float listenerFromBackWall = 1.5f;
    double maxSourceDistance (const Room&);       // listener -> 0.3 m before the far wall (>= 1.5 m)
    double metresAt (const Room&, double distance01);
    double distance01At (const Room&, double metres);
    // kept for older callers: clamps metres into the room
    double distanceInRoom (const Room&, double metres);

    // The natural room sound (klangkern/Raumklang.h): continuous decay over frequency, growing echo density
    juce::AudioBuffer<double> natuerlicherImpuls (const Room&, double sampleRate);

    // Impulse responses with another sample rate: windowed sinc (Kaiser, 100 dB), linear phase
    juce::AudioBuffer<double> wandleRate (const juce::AudioBuffer<double>&, double von, double nach);
}
