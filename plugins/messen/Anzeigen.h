#pragma once
#include "MessProzessor.h"
#include "oberflaeche/Look.h"
#include <functional>
#define U8(x) juce::String::fromUTF8 (x)

// What the window has read from the core for this frame. All displays draw from it, so the core is locked only once.
struct Blick
{
    double m = -200, s = -200, psr = 0, korr = 1, rate = 48000, bpm = 0, ppq = -1, sek = 0, gleich = 0; int takt = 4, nenner = 4; bool spielt = false; std::int64_t verloren = 0; std::uint32_t bits = 0; bool ueberVoll = false;
    float spitze[2] {}, tp[2] {}, halt[2] {}, haltTp[2] {}, rms[2] {}, rms600[2] {}, vu[2] {}, ppm1[2] {}, ppm2[2] {}; double haltSeit[2] {};
    Mess::Spektrum::Bild live, oben; std::array<double, Mess::spalten> mittelL {}, mittelR {}, mittelX {}; std::array<double, Mess::terzen> terz {}, terzMax {}; std::array<float, Mess::spalten> ruhe {};
    Mess::Grundton ton; std::array<double, 2> stimmung {};
    std::vector<float> rohL, rohR;               // newest last
    // slower
    Mess::Werte seit, song; std::vector<Mess::Zelle> karte; std::vector<Mess::Welle> wellen; std::vector<Mess::Anschlag> schlaege; std::vector<Mess::Ereignis> ereignisse; std::vector<Mess::Kurz> strom;
    std::vector<float> songM, songS; Mess::Klangbild bild, ziel; std::vector<MessProzessor::Teil> teile; std::vector<Mess::Tonart> tonarten; Mess::Tempo tempo; std::vector<Mess::Hinweis> hinweise; Mess::Ausklang ausklang; Mess::Hallanteil hall; double brummen = 0, brummDb = 0;
    int nummer = 0;                              // counts the slow updates
    double auswahlVon = 0, auswahlBis = 0; Mess::Werte auswahl;                                       // section marked with the mouse
};

namespace Zeichne
{
using G = juce::Graphics; using R = juce::Rectangle<float>;
juce::String db (double v, int stellen = 1, bool vz = false);                                         // German number, dash for nothing
juce::String zeit (double s, bool zehntel = false);
juce::Colour hitze (float v);                                                                          // 0..1
void text (G&, const juce::String&, R, float groesse, juce::Colour, int gewicht = 0, juce::Justification = juce::Justification::centredLeft);
void leer (G&, R, const juce::String&);
inline float hzX (double hz, R r, double von = 20, double bis = 20000) { return r.getX() + r.getWidth() * (float) (std::log (hz / von) / std::log (bis / von)); }
inline double xHz (float x, R r, double von = 20, double bis = 20000) { return von * std::pow (bis / von, (double) ((x - r.getX()) / r.getWidth())); }
void hzAchse (G&, R, double von = 20, double bis = 20000);
}

class Anzeige : public juce::Component, public juce::SettableTooltipClient
{
public:
    Anzeige (MessProzessor& pr, const Blick& bl, juce::String t, const char* hilfe) : p (pr), b (bl), titel (std::move (t)) { setTooltip (U8 (hilfe)); setOpaque (false); }
    void paint (juce::Graphics&) override;
    void resized() override { legeAus (innen().toNearestInt()); }
    virtual void male (juce::Graphics&, juce::Rectangle<float>) = 0;
    virtual void neu() { repaint(); }            // every frame, when something may have moved
    virtual void legeAus (juce::Rectangle<int>) {}
    virtual int brauchtRoh() const { return 0; } // samples per frame
    juce::Rectangle<float> innen() const { return getLocalBounds().toFloat().reduced (12, 10).withTrimmedTop (24); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.y < 34 && gross) gross (this); }
    std::function<void (Anzeige*)> gross; juce::String id; bool titelWeg = false; int platzImTitel = 0;     // room for a button of the page right after the title
    int titelBreite() const;
protected:
    juce::TextButton& knopf (const juce::String& t, const char* h, std::function<void()> f);          // small button in the title row
    juce::TextButton& schalter (const char* id, const juce::String& t, const char* h, bool sonst = false);
    juce::TextButton& wahl (const char* id, juce::StringArray, const char* h, int sonst = 0);
    double z (const char* i, double sonst) const { return p.zahl (i, sonst); }
    void legeKnoepfe();
    MessProzessor& p; const Blick& b; juce::String titel; std::vector<std::unique_ptr<juce::TextButton>> knoepfe;
};

struct AnzeigenArt { const char* id; const char* name; const char* gruppe; std::unique_ptr<Anzeige> (*baue) (MessProzessor&, Blick&); };
const std::vector<AnzeigenArt>& anzeigenArten();
void anzeigenTeil1 (std::vector<AnzeigenArt>&); void anzeigenTeil2 (std::vector<AnzeigenArt>&);
std::unique_ptr<Anzeige> baueAnzeige (const juce::String& id, MessProzessor&, Blick&);
template <class A> std::unique_ptr<Anzeige> mache (MessProzessor& p, Blick& b) { return std::make_unique<A> (p, b); }
