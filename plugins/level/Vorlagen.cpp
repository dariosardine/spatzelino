#include "Vorlagen.h"
#define U8(x) juce::String::fromUTF8 (x)

namespace Vorlagen
{
const std::vector<Instrument>& instrumente()
{
    constexpr int D = 0, A = 1, G = 2; constexpr double still = -80;
    static const std::vector<Instrument> l {
    // id, name, group, kind, target, peak, range, ride, speed, silence, depth, close, open, amount, low cut, s
    { "leadvocal",   "Lead Vocal", "Gesang",                          D, -18, -6, 6, 6,  80, true, still, 200, 10,  80, 80, 70, "lead vocal|main vocal|lead voc|leadvox|hauptstimme|vocal lead|lead voice|klimax|gesang*|vocals*|vocal*|vox*|stimme*" },
    { "leadintim",   "Lead Vocal intim, Flüstern", "Gesang",          D, -18, -6, 5, 6, 150, true, -20,   400, 20,  70, 80, 80, "intim|flüster|fluester|whisper|hauch" },
    { "rap",         "Rap, Sprache", "Gesang",                        D, -18, -6, 4, 6,  30, true, still, 100,  5,  90, 80, 70, "rap|sprache|speech|spoken|podcast|sprecher" },
    { "backing",     "Harmony und Backing Vocal", "Gesang",           D, -20, -6, 4, 6,  50, true, still, 150, 10, 100, 100, 70, "harmony|backing|background|back voc|bgv|zweitstimme|harmonie|hintergrund" },
    { "chor",        "Chor", "Gesang",                                D, -20, -6, 7, 3, 250, true, -20,   600, 20,  60, 80, 50, "chor|choir|chorus voc" },
    { "doppelung",   "Doppelung, Adlib", "Gesang",                    D, -20, -6, 4, 6,  50, true, still, 150, 10, 100, 100, 70, "doppel|double|adlib|ad-lib|ad lib|dub voc" },
    { "vocalchop",   "Vocal-Chop", "Gesang",                          G, -18, -6, 4, 0,  50, true, still, 100,  5,  80, 0, 0, "chop" },
    { "growl",       "Growl und Schrei", "Gesang",                    D, -18, -6, 4, 4,  50, true, still, 150, 10,  80, 80, 50, "growl|scream|schrei|shout voc" },
    { "gang",        "Gangshouts", "Gesang",                          G, -20, -6, 6, 0, 100, true, still, 200, 10,  80, 80, 50, "gang" },

    { "ebass",       "E-Bass", "Bass",                                D, -18, -6, 4, 4,  60, true, still, 150, 10,  90, 0, 0, "e-bass|ebass|bassgitarre|bass gui|bass*" },
    { "synthbass",   "Synth-Bass, 808", "Bass",                       D, -18, -6, 3, 0,  60, true, still, 150, 10,  90, 0, 0, "synth bass|synth-bass|808|sub bass|subbass|reese" },
    { "kontrabass",  "Kontrabass", "Bass",                            D, -18, -6, 6, 4, 120, true, -20,   300, 10,  90, 0, 0, "kontrabass|double bass|upright" },
    { "kontrapickup","Kontrabass-Tonabnehmer", "Bass",                D, -18, -6, 6, 0, 120, true, -20,   300, 10,  90, 0, 0, "kontrabass pickup|kontrabass di" },
    { "slapbass",    "Slap-Bass", "Bass",                             G, -18, -8, 6, 2,  60, true, still, 150, 10,  90, 0, 0, "slap" },
    { "dibass",      "DI-Bass", "Bass",                               G, -18, -10, 6, 0, 60, true, still, 150, 10,  90, 0, 0, "bass di|di bass|di-bass" },
    { "basszerr",    "Bass-Zerrspur", "Bass",                         D, -18, -6, 3, 0,  60, true, still, 150, 10,  90, 0, 0, "bass dist|bass zerr|bass drive" },

    { "akgezupft",   "Akustikgitarre gezupft", "Gitarre",             G, -20, -6, 7, 3, 150, true, -20,   600, 10,  70, 70, 0, "fingerstyle|gezupft|picking|konzertgitarre|nylon" },
    { "akgeschlagen","Akustikgitarre geschlagen", "Gitarre",          G, -18, -6, 6, 3, 120, true, -24,   400, 10,  70, 70, 0, "acoustic guitar|akustikgitarre|acoustic gui|akustik*|strumming|a-git|westerngitarre|ukulele" },
    { "egclean",     "E-Gitarre clean", "Gitarre",                    G, -18, -6, 6, 3, 100, true, still, 300, 10,  80, 70, 0, "clean gui|clean git|chord e-guitar|e-guitar*|e-gitarre*|egitarre*|e-git*|electric guitar*|rhythm gui*|gitarre*|guitar*" },
    { "egzerr",      "E-Gitarre verzerrt", "Gitarre",                 D, -18, -6, 4, 0, 100, true, still, 150,  5,  80, 70, 0, "dist gui|verzerrt|crunch|high gain|heavy gui" },
    { "sologitarre", "Lead- und Solo-Gitarre", "Gitarre",             D, -18, -6, 5, 3, 120, true, still, 300, 10,  80, 70, 0, "lead e-guitar|lead guitar|lead gui|lead git|sologitarre|solo gui|solo git" },
    { "digitarre",   "DI-Gitarre", "Gitarre",                         G, -18, -10, 6, 0, 100, true, still, 200, 10, 80, 0, 0, "guitar di|gitarre di|di gui|di git|di-git" },
    { "wand",        "Gitarrenwand", "Gitarre",                       D, -18, -6, 3, 0, 100, true, still, 150,  5,  80, 70, 0, "wall|gitarrenwand" },
    { "skank",       "Funk- und Skank-Gitarre", "Gitarre",            A, -12, -6, 6, 0, 100, true, still, 200, 10,  80, 70, 0, "skank|funk gui|funk git" },

    { "klavier",     "Klavier", "Tasten",                             G, -20, -6, 10, 0, 200, true, still, 500, 10, 70, 0, 0, "klavier|piano|flügel|fluegel|grand" },
    { "epiano",      "E-Piano, Orgel", "Tasten",                      D, -18, -6, 6, 0, 200, true, still, 500, 10,  70, 0, 0, "e-piano|epiano|rhodes|wurli|orgel|organ|hammond" },
    { "clavinet",    "Clavinet, Celesta", "Tasten",                   G, -20, -6, 7, 0, 200, true, still, 500, 10,  70, 0, 0, "clavi|celesta|cembalo|harpsi|glockenspiel" },
    { "kirchenorgel","Kirchenorgel", "Tasten",                        D, -20, -6, 12, 0, 500, true, still, 800, 20, 60, 0, 0, "kirchenorgel|pipe organ|church organ" },
    { "pad",         "Synth-Pad, Flächen", "Tasten",                  D, -20, -6, 6, 0, 800, true, still, 500, 10,  70, 0, 0, "pad|synth-pad|synth pad|fläche|flaeche|drone" },
    { "synthlead",   "Synth-Lead", "Tasten",                          D, -18, -6, 5, 0,  60, true, still, 300, 10,  70, 0, 0, "synth lead|synth-lead|synth*|arp|pluck" },

    { "streicher",   "Streicher-Ensemble", "Orchester",               D, -20, -6, 10, 0, 600, true, still, 500, 10, 60, 0, 0, "streicher|strings|ensemble|cellos|chellos|violinen|violins" },
    { "sologeige",   "Solo-Geige, -Viola, -Cello", "Orchester",       D, -18, -6, 8, 3, 250, true, -20,   500, 20,  60, 0, 0, "geige|violine|violin|viola|bratsche|cello|fiddle" },
    { "saxophon",    "Saxophon", "Orchester",                         D, -18, -6, 7, 5, 120, true, still, 250, 10,  80, 80, 0, "saxophon|saxophone|sax" },
    { "blech",       "Horn, Trompete, Posaune", "Orchester",          D, -18, -6, 8, 4, 120, true, -24,   300, 10,  80, 80, 0, "horn*|trompete|trumpet|posaune|trombone|flügelhorn" },
    { "blaesersatz", "Bläsersatz", "Orchester",                       D, -18, -6, 7, 3, 120, true, -24,   300, 10,  80, 80, 0, "bläser|blaeser|brass|horn section" },
    { "floete",      "Flöte, Klarinette", "Orchester",                D, -20, -6, 7, 4, 150, true, -20,   300, 10,  80, 80, 0, "flöte|floete|flute|klarinette|clarinet" },
    { "oboe",        "Oboe, Fagott, Tuba, Melodica", "Orchester",     D, -20, -6, 7, 4, 150, true, -20,   300, 10,  80, 80, 0, "oboe|fagott|bassoon|tuba|melodica|mundharmonika|harmonica|akkordeon" },
    { "harfe",       "Harfe", "Orchester",                            G, -20, -6, 10, 0, 200, true, -20,   800, 10, 70, 0, 0, "harfe|harp" },
    { "hauptmikro",  "Hauptmikrofon, Outrigger, Stütze", "Orchester", G, -22, -10, 6, 0, 500, false, -6, 1000, 20, 50, 0, 0, "decca|outrigger|hauptmikro|main mic|stütze" },

    { "kick",        "Kick In, Kick Out, Kick Sub", "Schlagzeug",     A, -10, -6, 6, 0,   0, false, -12, 150, 1,   50, 0, 0, "kick|bassdrum|bass drum|bd|kik" },
    { "snare",       "Snare Top, Snare Bottom", "Schlagzeug",         A, -10, -6, 6, 0,   0, false, -12, 150, 1,   50, 100, 0, "snare|sn top|sn bot" },
    { "toms",        "Toms", "Schlagzeug",                            A, -10, -6, 6, 0,   0, false, -12, 150, 1,   50, 0, 0, "tom|floortom|racktom" },
    { "hihat",       "Hi-Hat, Ride", "Schlagzeug",                    A, -14, -6, 6, 0,   0, false, -12, 150, 1,   50, 200, 0, "hi-hat|hihat|hi hat|hh|ride" },
    { "overhead",    "Overhead L und R", "Schlagzeug",                G, -22, -10, 6, 0, 500, false, -6, 1000, 20, 50, 100, 0, "overhead|oh" },
    { "raum",        "Raum- und Ambience-Mikrofone", "Schlagzeug",    G, -22, -10, 6, 0, 500, false, -6, 1000, 20, 50, 0, 0, "room|raum|ambience|ambient mic|amb" },
    { "clap",        "Clap, Snaps, Rimshot, Trigger", "Schlagzeug",   A, -10, -6, 6, 0,   0, false, -12, 150, 1,   50, 0, 0, "clap|snap|rimshot|trigger" },
    { "shaker",      "Shaker, Schellenkranz", "Schlagzeug",           A, -14, -6, 6, 0,   0, false, -12, 150, 1,   50, 200, 0, "shaker|schellenkranz|tambourin|tamb" },
    { "percussion",  "Congas, Cajon, Handpercussion", "Schlagzeug",   A, -12, -6, 6, 0,   0, false, -12, 150, 1,   50, 0, 0, "conga|cajon|bongo|perc|djembe" },
    { "taiko",       "Taiko, Pauke, Große Trommel", "Schlagzeug",     A, -10, -6, 6, 0,   0, false, -12, 300, 1,   50, 0, 0, "taiko|pauke|timpani|große trommel|gran cassa" },
    { "becken",      "Orchesterbecken", "Schlagzeug",                 A, -14, -6, 6, 0,   0, false, -12, 1000, 1,  50, 0, 0, "becken|cymbal|crash" },
    { "drumloop",    "Drum-Loop, ganzes Schlagzeug", "Schlagzeug",    G, -18, -6, 6, 0, 300, false, -12, 300, 1,   50, 0, 0, "drum loop|drumloop|drums*|schlagzeug*|loop*|kit*" },

    { "beat",        "Fertiger Beat", "Sonstiges",                    G, -18, -6, 6, 0, 300, false, -12, 500, 10,  50, 0, 0, "beat|instrumental" },
    { "sample",      "Sample", "Sonstiges",                           G, -18, -6, 6, 0, 300, true, still, 200, 5,   70, 0, 0, "sample" },
    { "effekte",     "Effekte, Atmo", "Sonstiges",                    G, -24, -6, 6, 0, 500, false, -6, 1000, 20,  50, 0, 0, "effekt|atmo|foley|fx|sfx|geräusch|noise" },
    { "riser",       "Riser und Impact, Braam, Sub-Drop", "Sonstiges", G, -18, -10, 6, 0, 500, false, -6, 1000, 20, 50, 0, 0, "riser|impact|braam|sub drop|subdrop|downlifter|uplifter" },
    { "return",      "Echo- und Hall-Return", "Sonstiges",            D, -24, -6, 6, 0, 500, false, -6, 2000, 20,  50, 0, 0, "return|reverb|hall|delay|echo*" },
    { "unbekannt",   "Unbekannt", "Sonstiges",                        G, -18, -6, 6, 0, 150, false, -12, 500, 10,  70, 0, 0, "" },

    { "drumbus",     "Drum-Bus", "Busse",                             G, -18, -6, 6, 0, 300, false, -6, 1000, 20,  50, 0, 0, "drum bus|drumbus|drum-bus|drum group" },
    { "vocalbus",    "Vocal-Bus", "Busse",                            D, -18, -6, 6, 0, 150, false, -6, 1000, 20,  50, 0, 0, "vocal bus|vocalbus|vocal-bus|voc bus|vox bus" },
    { "instbus",     "Instrumenten-Bus", "Busse",                     D, -18, -6, 6, 0, 300, false, -6, 1000, 20,  50, 0, 0, "instrument bus|inst bus|guitar bus|gitarren bus|music bus" },
    { "fxbus",       "Hall- und Delay-Return (Bus)", "Busse",         D, -22, -6, 6, 0, 500, false, -6, 2000, 20,  50, 0, 0, "fx bus|reverb bus|hall bus|delay bus" },
    { "summe",       "Summe", "Busse",                                G, -18, -6, 6, 0, 500, false, -6, 2000, 20,  50, 0, 0, "stereo out|summe|master|mix bus|mixbus" },
    };
    return l;
}

const std::vector<Genre>& genres()
{
    // range +- dB, song dynamics %, speed factor, closing factor, groups without ride, classical
    static const std::vector<Genre> l {
        { "ballade",   "Ballade", 2, 100, 1.5, 1.5, "", false },            { "indie",     "Indie, Pop-Rock", 1, 90, 1, 1, "", false },
        { "pop",       "Pop", 0, 70, 1, 1, "", false },                     { "hiphop",    "Hip-Hop, Trap", -2, 60, 0.5, 1, "", false },
        { "rnb",       "R&B, Soul", 0, 80, 1, 1, "", false },               { "rock",      "Rock", 0, 80, 1, 1, "", false },
        { "metal",     "Metal", -2, 60, 0.5, 1, "", false },                { "edm",       "Elektronisch, EDM", -2, 60, 0.5, 1, "", false },
        { "jazz",      "Jazz, Akustik", 4, 100, 1.5, 1.5, "", false },      { "film",      "Filmmusik", 4, 100, 1.5, 1.5, "", false },
        { "shoegaze",  "Shoegaze, Ambient", 0, 80, 1, 1, "", false },       { "lofi",      "Lo-Fi, Boom Bap", -2, 60, 1, 1, "", false },
        { "funk",      "Funk, Disco", -1, 70, 1, 1, "", false },            { "house",     "House, Techno", -3, 60, 0.5, 1, "Schlagzeug|Tasten", false },
        { "dnb",       "Drum and Bass", -3, 60, 0.5, 1, "Schlagzeug|Bass", false }, { "reggae", "Reggae, Dub", 1, 90, 1, 1, "Sonstiges", false },
        { "klassik",   "Klassik", 4, 100, 1.5, 1.5, "", true },             { "trailer",   "Hybrid-Trailer", -2, 90, 1, 1, "", false },
    };
    return l;
}

const Instrument* instrument (const juce::String& id) { for (auto& i : instrumente()) if (id == i.id) return &i; return nullptr; }
const Genre* genre (const juce::String& id) { for (auto& g : genres()) if (id == g.id) return &g; return nullptr; }

Werte werte (const Instrument& i, const Genre* g)
{
    Werte w;
    w["ziel"] = i.ziel; w["messwert"] = 0; w["messart"] = i.messart; w["anteil"] = 10; w["spitzenAn"] = 1; w["spitzen"] = i.spitze;
    w["lowcutAn"] = i.lowcut > 0 ? 1 : 0; w["lowcut"] = i.lowcut > 0 ? i.lowcut : 80; w["slaute"] = i.slaute;
    w["ride"] = i.ride > 0 ? 1 : 0; w["spanne"] = i.spanne; w["hoch"] = w["runter"] = i.ride > 0 ? i.ride : 3; w["zeitebene"] = 1.5;
    w["tempoGleich"] = 1; w["tempoHoch"] = w["tempoRunter"] = i.tempo; w["dynamik"] = 100; w["staerke"] = i.staerke; w["weich"] = 2; w["schutz"] = -50; w["toene"] = 1;
    w["atmer"] = 0; w["atmerEmpf"] = 50;
    w["stille"] = i.stille ? 1 : 0; w["stilleDb"] = i.stilleDb; w["pauseSchwelle"] = -91; w["pauseKurz"] = 0.5; w["schliessen"] = i.schliessen; w["oeffnen"] = i.oeffnen;
    w["vorlauf"] = 20; w["nachlauf"] = 150; w["abstand"] = 4;
    if (g != nullptr)
    {
        w["spanne"] = juce::jlimit (2.0, 24.0, i.spanne + g->spanne); w["dynamik"] = g->dynamik;
        w["tempoHoch"] = w["tempoRunter"] = juce::jmin (2000.0, std::round (i.tempo * g->tempo)); w["schliessen"] = juce::jmin (2000.0, std::round (i.schliessen * g->schliessen));
        if (g->klassik) w["ride"] = w["stille"] = 0;
        if (*g->rideAus != 0 && juce::StringArray::fromTokens (g->rideAus, "|", {}).contains (i.gruppe)) w["ride"] = 0;
    }
    return w;
}

static juce::String norm (const juce::String& s)
{
    auto t = s.toLowerCase().replaceCharacters ("_./()[]", "       ");
    while (t.contains ("  ")) t = t.replace ("  ", " ");
    return " " + t.trim() + " ";
}
const Instrument* erkenne (const juce::String& spurname)
{
    const auto n = norm (spurname);
    const Instrument* beste = nullptr; int laenge = 0;
    for (auto& i : instrumente())
        for (auto& roh : juce::StringArray::fromTokens (U8 (i.woerter), "|", {}))
        {
            // a star marks a general word: "Vocal Chor" is a choir, "Synth-Pad" a pad
            const auto w = roh.trimCharactersAtEnd ("*"); const int zaehlt = roh.endsWithChar ('*') ? 1 : 100 + w.length();
            // short words must stand alone ("oh" is no part of "bohne"), long ones may be a part ("floortom_1")
            const bool da = w.length() <= 4 ? n.contains (" " + w + " ") || n.contains (" " + w + "1") || n.contains (" " + w + "2") || n.contains (" " + w + "s ") : n.contains (w);
            if (da && zaehlt > laenge) { beste = &i; laenge = zaehlt; }
        }
    return beste;
}

juce::String paarPartner (const juce::String& name, const juce::StringArray& alle)
{
    static const std::pair<const char*, const char*> paare[] = { { " l ", " r " }, { " left ", " right " }, { " links ", " rechts " }, { " li ", " re " }, { " 1 ", " 2 " }, { " in ", " out " }, { " top ", " bottom " }, { " top ", " bot " } };
    const auto n = norm (name);
    for (auto& [a, b] : paare)
        for (int i = 0; i < 2; ++i)
        {
            const char* von = i == 0 ? a : b; const char* nach = i == 0 ? b : a;
            if (! n.contains (von)) continue;
            const auto gesucht = n.replace (von, nach);
            for (auto& k : alle) if (k != name && norm (k) == gesucht) return k;
        }
    return {};
}

juce::File ordner() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino/Level/Presets"); }
static juce::File favDatei() { return ordner().getChildFile ("Favoriten.txt"); }
juce::StringArray favoriten() { juce::StringArray a; favDatei().readLines (a); a.removeEmptyStrings(); return a; }
void setzeFavorit (const juce::String& n, bool an)
{
    auto a = favoriten(); a.removeString (n); if (an) a.add (n);
    ordner().createDirectory(); favDatei().replaceWithText (a.joinIntoString ("\n"));
}
std::vector<Eigene> eigene()
{
    std::vector<Eigene> v; const auto f = favoriten();
    auto d = ordner().findChildFiles (juce::File::findFiles, false, "*.xml"); d.sort();
    for (auto& x : d) v.push_back ({ x.getFileNameWithoutExtension(), x, f.contains (x.getFileNameWithoutExtension()) });
    return v;
}
bool speichere (const juce::String& name, const Werte& w, const juce::String& i, const juce::String& g)
{
    const auto n = juce::File::createLegalFileName (name.trim());
    if (n.isEmpty() || ! ordner().createDirectory()) return false;
    juce::XmlElement x ("SpatzelinoLevelPreset"); x.setAttribute ("format", 1); x.setAttribute ("instrument", i); x.setAttribute ("genre", g);
    for (auto& [id, v] : w) { auto* e = x.createNewChildElement ("Wert"); e->setAttribute ("id", id); e->setAttribute ("w", v); }
    return x.writeTo (ordner().getChildFile (n + ".xml"));
}
bool lade (const juce::File& f, Werte& w, juce::String& i, juce::String& g)
{
    const auto x = juce::parseXML (f);
    if (x == nullptr || ! x->hasTagName ("SpatzelinoLevelPreset")) return false;
    i = x->getStringAttribute ("instrument"); g = x->getStringAttribute ("genre");
    for (auto* e : x->getChildWithTagNameIterator ("Wert")) if (const double v = e->getDoubleAttribute ("w"); std::isfinite (v)) w[e->getStringAttribute ("id")] = v;
    return ! w.empty();
}
}
