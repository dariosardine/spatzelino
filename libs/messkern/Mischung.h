#pragma once
#include "Auswertung.h"

// How the tracks work together: roles, their place in the mix, tempo over time, pairs of attacks.
namespace Mess
{
enum Rolle { schlagzeug, bass, instrumente, gesang, effekte, rollenZahl };
const char* rollenName (int);
int rolleAus (std::string nameKlein);                                                                 // guess from the name of the track, lower case

// How loud does every track arrive in the master? Fader, panorama and plugins behind the measuring point are
// invisible for a plugin, but the energies of the tracks have to add up to the master in every moment and range.
struct Faderschaetzung { std::vector<double> db; std::vector<bool> sicher; double guete = 0; };       // guete 0..1, sicher = this track can be told apart from the others
Faderschaetzung schaetzeFader (const std::vector<Zelle>& summe, const std::vector<const std::vector<Zelle>*>& spuren);

struct Mixspur { const std::vector<Zelle>* song; int rolle = instrumente; double db = 0; };           // db = way into the mix
struct Rollenwert { bool da = false, mitZiel = false; double lufs = nichts, anteil = nichts, ziel = 0; };       // anteil = against everything together, ziel = own minus reference where this role shapes the sound, dB
std::array<Rollenwert, rollenZahl> rollenBalance (const std::vector<Mixspur>&, size_t von, size_t bis, const Klangbild* ziel);

struct Tempoverlauf { std::vector<std::pair<double, double>> punkte; double mitte = 0, streuung = 0, drift = 0; std::vector<std::pair<double, double>> spruenge; };      // s and BPM; drift = BPM per minute; jumps: place and change in BPM
Tempoverlauf tempoVerlauf (const std::vector<Anschlag>&);
struct Nahttempo { bool da = false; double vor = 0, nach = 0, versatz = 0; };                         // BPM before and after, ms by which the beat jumps
Nahttempo tempoAnNaht (const std::vector<Anschlag>&, double t, double bpm);

struct Paar { double t = 0, ms = 0, db = 0, cent = 0, ppq = -1; int art = 0; bool ton = false; };      // art 0 on both, 1 only on a, 2 only on b, 3 only on b and very quiet: probably a false trigger
std::vector<Anschlag> mitTon (std::vector<Anschlag>, const std::vector<Zelle>& karte);              // fills in the pitch of every attack
std::vector<Paar> paare (const std::vector<Anschlag>& a, const std::vector<Anschlag>& b, double fenster = 0.06);
struct Hallanteil { double anteil = 0; int stellen = 0; };                                            // 0..1 of the energy
Hallanteil hallanteil (const std::vector<Welle>&);
}
