#include "Bericht.h"
using namespace Verzeichnis;
#define U8(x) juce::String::fromUTF8 (x)

namespace Bericht
{
namespace
{
    std::vector<const Platz*> lebende()
    {
        std::vector<const Platz*> v;
        for (auto& p : kopf().plaetze) if (lebt (p)) v.push_back (&p);
        return v;
    }
    juce::String hex (std::uint64_t v) { return v == 0 ? "-" : juce::String::toHexString ((juce::int64) v); }
    juce::String oder (const juce::String& s) { return s.isEmpty() ? juce::String ("-") : s; }
    juce::String ortText (const Platz& p)
    {
        if ((p.kanalFelder.load() & feldOrt) == 0) return "nicht gemeldet";
        return p.ort.load() == 0 ? "vor dem Fader" : p.ort.load() == 1 ? "nach dem Fader" : "als Panner";
    }
}

std::vector<Antwort> antworten (int platz)
{
    std::vector<Antwort> a;
    if (platz < 0) return { { U8 ("Platz im Verzeichnis"), U8 ("voll, mehr als 256 Plugins"), Stand::nein } };
    const auto& ich = kopf().plaetze[platz];
    const auto alle = lebende();
    const auto felder = ich.kanalFelder.load();
    const bool gemeldet = ich.kanalMeldungen.load() > 0;
    const auto offen = [&] (bool da) { return da ? Stand::ja : gemeldet ? Stand::nein : Stand::wartet; };

    a.push_back ({ U8 ("Spurname"), oder (ich.kanalName.lies()), offen ((felder & feldName) != 0) });
    a.push_back ({ U8 ("Eindeutige Kanal-Kennung"), (felder & feldUid) != 0 ? ich.kanalUid.lies() : U8 ("kommt nicht an"), offen ((felder & feldUid) != 0) });
    a.push_back ({ U8 ("Ort im Kanal"), ortText (ich), offen ((felder & feldOrt) != 0) });

    int gleiche = 0;
    for (auto* p : alle)
        if (p != &ich && ich.kanalHash.load() != 0 && p->kanalHash.load() == ich.kanalHash.load()) ++gleiche;
    a.push_back ({ U8 ("Andere Testplugins auf dieser Spur"), juce::String (gleiche), gleiche > 0 ? Stand::ja : Stand::wartet });

    const auto r = reihenfolge (ich);
    a.push_back ({ U8 ("Platz in der Insert-Kette"), r.stimmen < 50 ? U8 ("bitte kurz abspielen") : U8 ("Nr. ") + juce::String (r.nummer) + ", " + juce::String (r.prozent) + U8 (" % sicher"),
                   r.stimmen < 50 ? Stand::wartet : r.prozent >= 99 ? Stand::ja : Stand::teils });
    const auto tempo = ich.tempo.load();
    a.push_back ({ U8 ("Tempo und Takt"), tempo > 0 ? juce::String (tempo, 2) + " BPM, " + juce::String (ich.taktZaehler.load()) + "/" + juce::String (ich.taktNenner.load()) : juce::String ("-"),
                   tempo > 0 ? Stand::ja : Stand::wartet });
    const int feld = ich.akkordFeldBloecke.load(), er = ich.akkordEreignisse.load();
    a.push_back ({ U8 ("Akkordspur"), feld + er == 0 ? U8 ("noch nichts angekommen") : U8 ("Akkord ") + oder (ich.akkordText.lies()) + ", Feld " + juce::String (feld) + U8 ("×, Ereignis ") + juce::String (er) + U8 ("×"),
                   feld + er > 0 ? Stand::ja : Stand::wartet });
    a.push_back ({ U8 ("Aufnahme-Status"), ich.nimmtAuf.load() != 0 ? U8 ("Aufnahme läuft") : U8 ("keine Aufnahme"), ich.nimmtAuf.load() != 0 ? Stand::ja : Stand::wartet });
    a.push_back ({ U8 ("Rechengenauigkeit"), juce::String (ich.bits.load()) + " Bit, " + juce::String (ich.abtastrate.load()) + " Hz, Block " + juce::String (ich.blockgroesse.load()),
                   ich.bits.load() == 64 ? Stand::ja : ich.bits.load() == 32 ? Stand::teils : Stand::wartet });
    a.push_back ({ U8 ("Testplugins insgesamt"), juce::String ((int) alle.size()), wirklichGeteilt() ? Stand::ja : Stand::nein });
    return a;
}

juce::String text (int platz)
{
    juce::String t;
    const auto z = [&t] (const juce::String& name, const juce::String& wert) { t << "  " << name.paddedRight (' ', 24) << wert << "\n"; };
    const auto alle = lebende();
    t << "SPATZELINO TESTBERICHT, Version " << JucePlugin_VersionString << "\n"
      << juce::Time::getCurrentTime().toString (true, true) << ", " << juce::SystemStats::getOperatingSystemName() << ", " << juce::SystemStats::getCpuModel() << "\n"
      << U8 ("Gemeinsamer Speicher: ") << (wirklichGeteilt() ? "ja" : "NEIN") << ", Instanzen: " << (int) alle.size() << "\n\n";

    int n = 0;
    for (auto* q : alle)
    {
        const auto& p = *q;
        const auto r = reihenfolge (p);
        juce::String stimmen;
        for (auto& s : p.stimmenPlatz) stimmen << s.load() << " ";
        t << "[" << ++n << "] " << oder (p.kanalName.lies()) << (platz >= 0 && q == &kopf().plaetze[platz] ? "   <- dieses Fenster" : "") << "\n";
        z ("Host / Prozess", oder (p.hostName.lies()) + " / " + juce::String (p.prozess.load()));
        z ("Kanal-Kennung", oder (p.kanalUid.lies()));
        z ("Laufzeit-ID / Index", juce::String (p.laufzeitId.load()) + " / " + juce::String (p.kanalIndex.load()));
        z ("Bereich / Nr.", oder (p.kanalBereich.lies()) + " / " + juce::String (p.bereichIndex.load()));
        z ("Ort", ortText (p));
        z ("Farbe", juce::String::toHexString ((int) p.farbe.load()));
        z ("Meldungen / Felder", juce::String (p.kanalMeldungen.load()) + " / " + juce::String (p.kanalFelder.load()));
        z ("Reihenfolge", juce::String (r.nummer) + " (" + juce::String (r.prozent) + " %), Stimmen: " + stimmen.trimEnd());
        z ("Projekt-ID", p.projektId.lies() + (p.ausProjektGeladen.load() != 0 ? " (geladen)" : " (neu)"));
        z ("Instanz-ID", p.instanzId.lies());
        z ("Host- / Handler-Zeiger", hex (p.hostZeiger.load()) + " / " + hex (p.handlerZeiger.load()));
        z ("Audio", juce::String (p.abtastrate.load()) + " Hz, Block " + juce::String (p.blockgroesse.load()) + ", " + juce::String (p.bits.load()) + " Bit, " + juce::String (p.kanaele.load()) + U8 (" Kanäle"));
        z (U8 ("Blöcke"), "live " + juce::String (p.bloeckeLive.load()) + ", vorab " + juce::String (p.bloeckeVorab.load()) + ", offline " + juce::String (p.bloeckeOffline.load()));
        z ("Transport", juce::String (p.laeuft.load() != 0 ? U8 ("läuft") : "steht") + ", " + (p.nimmtAuf.load() != 0 ? "nimmt auf" : "nimmt nicht auf") + ", Sample " + juce::String (p.position.load()) + ", Schlag " + juce::String (p.ppq.load(), 3));
        z ("Tempo", juce::String (p.tempo.load(), 3) + ", " + juce::String (p.taktZaehler.load()) + "/" + juce::String (p.taktNenner.load()) + ", Kontext 0x" + juce::String::toHexString (p.kontextFelder.load()));
        z ("Akkord", oder (p.akkordText.lies()) + ", Grundton " + juce::String (p.akkordGrundton.load()) + ", Bass " + juce::String (p.akkordBass.load()) + ", Maske 0x" + juce::String::toHexString (p.akkordMaske.load())
                     + ", Feld " + juce::String (p.akkordFeldBloecke.load()) + "x, Ereignis " + juce::String (p.akkordEreignisse.load()) + "x");
        z ("Skala / Noten", oder (p.skalenText.lies()) + ", " + juce::String (p.skalenEreignisse.load()) + "x / " + juce::String (p.notenEreignisse.load()) + "x");
        t << "\n";
    }
    t << "ENDE\n";
    return t;
}
}
