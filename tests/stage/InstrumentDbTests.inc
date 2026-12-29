// Tests of the instrument database (InstrumentDb.h): recognition of track names and session arrangement.
// Included by DspTests.cpp (uses its check() helper); call instrumentDbTests() from main.
#include <cmath>
#include <set>
#include "InstrumentDb.h"

static void instrumentDbTests()
{
    // names as in a real Cubase session: numbered, German/English mixed
    {
        auto id = [] (const char* n) { const auto m = InstrumentDb::recognise (juce::String::fromUTF8 (n)); return juce::String (m.profile != nullptr ? m.profile->id : "?"); };
        auto num = [] (const char* n) { return InstrumentDb::recognise (juce::String::fromUTF8 (n)).number; };
        check (num ("06 Racktom 1") == 1 && num ("07 Racktom 2") == 2 && num ("30 Geigen Ensemble 1") == 1 && num ("1st Violins") == 1,
               "InstrumentDb: Spurnummer vorne ('06 Racktom 1') ist keine Instrumentnummer", (float) num ("06 Racktom 1"));
        check (id ("30 Geigen Ensemble 1") == "violin_1" && id ("31 Geigen Ensemble 2") == "violin_2" && id ("Violinen") == "violin_1" && id ("Solo Geige") == "violin_solo",
               "InstrumentDb: Geigen-Ensemble = 1./2. Geigen, Solo-Geige bleibt solo", 1);
        check (id ("25 Lead E-Guitar") == "gtr_lead" && id ("Lead E-Gitarre") == "gtr_lead", "InstrumentDb: 'Lead E-Guitar' = Lead-Gitarre", 1);
        check (id ("38 Schellenkranz") == "tambourine", "InstrumentDb: Schellenkranz = Tamburin", 1);
    }
    using namespace InstrumentDb;

    // name -> expected profile id ("?" = unknown), side, number
    auto rec = [] (const char* name, const char* id, int side = 0, int number = 0)
    {
        const auto r = recognise (juce::String::fromUTF8 (name));
        const juce::String got = r.profile != nullptr ? juce::String (r.profile->id) : juce::String ("?");
        const bool ok = got == id && r.side == side && r.number == number;
        check (ok, "InstrumentDb: \"" + juce::String::fromUTF8 (name) + "\" -> " + id + " (side " + juce::String (side) + ", Nr. " + juce::String (number)
                       + "), erkannt: " + got + " / " + juce::String (r.side) + " / " + juce::String (r.number), ok ? 0.0 : 1.0);
    };

    {   // database sanity: unique ids, ranges
        const auto& all = allProfiles();
        std::set<juce::String> ids;
        bool ranges = true;
        for (auto& p : all)
        {
            ids.insert (juce::String (p.id));
            ranges = ranges && p.pan >= -100 && p.pan <= 100 && p.distance >= 0 && p.distance <= 100 && p.height >= -45 && p.height <= 45
                     && p.width >= 0 && p.width <= 200 && p.radiation >= 1 && p.radiation <= 5 && p.size >= 0 && p.size <= 100 && p.icon >= 1 && p.icon <= 10;
        }
        check (all.size() >= 150, "InstrumentDb: mindestens 150 Profile", (double) all.size());
        check (ids.size() == all.size(), "InstrumentDb: Profil-IDs eindeutig", (double) (all.size() - ids.size()));
        check (ranges, "InstrumentDb: alle Profilwerte im gueltigen Bereich", 0.0);
        const auto r = recognise ("Kick In");
        check (r.confidence > 0.0f && r.confidence <= 1.0f, "InstrumentDb: Konfidenz in (0,1]", r.confidence);
    }

    // ---- drums
    rec ("Kick In", "kick_in");            rec ("Kick Out", "kick_out");        rec ("Kick Sub", "kick_sub");      rec ("Subkick", "kick_sub");
    rec ("BD", "kick");                    rec ("Bassdrum", "kick");            rec ("Kik", "kick");               rec ("KCK", "kick");
    rec ("Kick", "kick");                  rec ("Kick Drum In", "kick_in");     rec ("KickIn", "kick_in");         rec ("Kick 808", "kick_sample");
    rec ("Snare Top", "snare_top");        rec ("Snare Bottom", "snare_bottom"); rec ("SNR", "snare");             rec ("Sn", "snare");
    rec ("Snare Up", "snare_top");         rec ("Snare Btm", "snare_bottom");   rec ("Snare Bot", "snare_bottom"); rec ("Snare Down", "snare_bottom");
    rec ("SnrBtm", "snare_bottom");        rec ("SnareBtm", "snare_bottom");    rec ("Snare", "snare");            rec ("Snare unten", "snare_bottom");
    rec ("Hihat", "hihat");                rec ("HH", "hihat");                 rec ("Hat", "hihat");              rec ("Hi-Hat Open", "hihat");
    rec ("Rack Tom 1", "tom_rack", 0, 1);  rec ("Rack Tom 2", "tom_rack", 0, 2); rec ("Floor Tom", "tom_floor");   rec ("Tom 1", "tom", 0, 1);
    rec ("Tom 3", "tom", 0, 3);            rec ("Toms", "tom_bus");             rec ("Tom Hi", "tom_rack", 0, 1);  rec ("Tom Lo", "tom_floor");
    rec ("OH L", "overhead", -1);          rec ("OH R", "overhead", 1);         rec ("Overhead L", "overhead", -1); rec ("OHL", "overhead", -1);
    rec ("OverheadR", "overhead", 1);      rec ("Overheads", "overhead_stereo"); rec ("Drum Room", "room");        rec ("Far Room", "room_far");
    rec ("Mono Room", "room_mono");        rec ("Trash", "drum_trash");         rec ("Ride", "ride");              rec ("Crash", "crash");
    rec ("China", "china");                rec ("Splash", "splash");            rec ("Cymbal", "cymbal");          rec ("Drum Bus", "drum_bus");
    rec ("Drums", "drum_bus");             rec ("Kit", "drum_bus");             rec ("Schlagzeug", "drum_bus");    rec ("Trigger", "drum_sample");
    rec ("808", "bass_808");               rec ("909", "drum_machine");         rec ("Clap", "clap");              rec ("Snap", "snap");
    rec ("Rim", "rimshot");                rec ("Rimshot", "rimshot");          rec ("Sidestick", "rimshot");      rec ("Drum OH L", "overhead", -1);

    // ---- percussion / orchestral percussion
    rec ("Shaker", "shaker");   rec ("Tambourine", "tambourine"); rec ("Tamb", "tambourine"); rec ("Conga", "conga");   rec ("Bongo", "bongo");
    rec ("Cajon", "cajon");     rec ("Djembe", "djembe");         rec ("Cowbell", "cowbell"); rec ("Woodblock", "woodblock"); rec ("Triangle", "triangle");
    rec ("Guiro", "guiro");     rec ("Cabasa", "cabasa");         rec ("Maracas", "maracas"); rec ("Claves", "claves"); rec ("Timbales", "timbales");
    rec ("Agogo", "agogo");     rec ("Udu", "udu");               rec ("Darbuka", "darbuka"); rec ("Tabla", "tabla");   rec ("Frame Drum", "frame_drum");
    rec ("Handpan", "handpan"); rec ("Chimes", "chimes");         rec ("Mark Tree", "mark_tree"); rec ("Perc", "perc");
    rec ("Timpani", "timpani"); rec ("Pauke", "timpani");         rec ("Glockenspiel", "glockenspiel"); rec ("Xylophone", "xylophone");
    rec ("Marimba", "marimba"); rec ("Vibraphone", "vibraphone"); rec ("Tubular Bells", "tubular_bells"); rec ("R\xC3\xB6hrenglocken", "tubular_bells");
    rec ("Celesta", "celesta"); rec ("Gong", "gong");             rec ("Tam-Tam", "gong");    rec ("Gran Cassa", "orch_bass_drum");
    rec ("Kleine Trommel", "orch_snare"); rec ("Orchestral Cymbals", "orch_cymbals");

    // ---- bass / guitars
    rec ("Bass DI", "bass_di");       rec ("Bass Amp", "bass_amp");      rec ("E-Bass", "bass_electric"); rec ("Bass", "bass_electric");
    rec ("Upright Bass", "bass_upright"); rec ("Kontrabass", "bass_upright"); rec ("Synth Bass", "bass_synth"); rec ("Sub Bass", "bass_sub");
    rec ("808 Bass", "bass_808");     rec ("Sub", "bass_sub");           rec ("Bassoon", "bassoon");      rec ("Fagott", "bassoon");
    rec ("Gtr 1", "gtr_electric", 0, 1); rec ("E-Gitarre", "gtr_electric"); rec ("Rhythm Gtr", "gtr_rhythm"); rec ("Lead Gtr", "gtr_lead");
    rec ("Akustikgitarre", "gtr_acoustic"); rec ("Acoustic Guitar", "gtr_acoustic"); rec ("Nylon", "gtr_classical"); rec ("Konzertgitarre", "gtr_classical");
    rec ("Gtr DI", "gtr_di");         rec ("Gtr Amp", "gtr_amp");        rec ("12 String", "gtr_12");     rec ("Slide Guitar", "gtr_slide");
    rec ("Pedal Steel", "gtr_pedalsteel"); rec ("Baritone Guitar", "gtr_baritone"); rec ("Gtr L", "gtr_electric", -1); rec ("Guitar R", "gtr_electric", 1);
    rec ("Westerngitarre", "gtr_acoustic"); rec ("Gtr 2 DI", "gtr_di", 0, 2);

    // ---- keys / synths / fx
    rec ("Piano", "piano");     rec ("Piano L", "piano", -1);    rec ("Fl\xC3\xBCgel", "piano_grand"); rec ("Upright Piano", "piano_upright");
    rec ("Rhodes", "rhodes");   rec ("Wurlitzer", "wurlitzer");  rec ("E-Piano", "epiano");   rec ("EP", "epiano");
    rec ("Clavinet", "clavinet"); rec ("Hammond", "organ");      rec ("Orgel", "organ");      rec ("B3", "organ");
    rec ("Cembalo", "harpsichord"); rec ("Akkordeon", "accordion"); rec ("Melodica", "melodica"); rec ("Keys", "keys");
    rec ("Pad", "synth_pad");   rec ("Organic Pad", "synth_pad"); rec ("Synth Lead", "synth_lead"); rec ("Arp", "synth_arp");
    rec ("Pluck", "synth_pluck"); rec ("Synth Strings", "synth_strings"); rec ("Brass Synth", "synth_brass"); rec ("Vocoder", "vocoder");
    rec ("Riser", "fx_riser");  rec ("Downlifter", "fx_downlifter"); rec ("Impact", "fx_impact"); rec ("Sweep", "fx_sweep");
    rec ("Noise", "fx_noise");  rec ("Drone", "fx_drone");       rec ("Texture", "fx_texture"); rec ("Atmo", "fx_atmo");
    rec ("Foley", "fx_foley");  rec ("SFX", "fx_foley");         rec ("FX", "fx");

    // ---- vocals
    rec ("Lead Vocal", "vocal_lead"); rec ("Lead Vox", "vocal_lead"); rec ("LV", "vocal_lead"); rec ("Main Vox", "vocal_lead");
    rec ("Hauptgesang", "vocal_lead"); rec ("Gesang", "vocal_lead");  rec ("Vocal", "vocal_lead"); rec ("Vox", "vocal_lead");
    rec ("Chorus Lead", "vocal_lead"); rec ("Female Vocal", "vocal_lead"); rec ("Double L", "vocal_double", -1); rec ("Vox Dbl R", "vocal_double", 1);
    rec ("Harmony", "vocal_harmony"); rec ("Harm 2", "vocal_harmony", 0, 2); rec ("Backing L", "vocal_backing", -1); rec ("BGV", "vocal_backing");
    rec ("BV 1", "vocal_backing", 0, 1); rec ("Adlibs", "vocal_adlib"); rec ("Whisper", "vocal_whisper"); rec ("Shout", "vocal_shout");
    rec ("Rap", "vocal_rap");   rec ("Talkbox", "vocal_talkbox"); rec ("Chor", "vocal_choir");  rec ("Choir", "vocal_choir");
    rec ("Sopran", "choir_soprano"); rec ("Alt", "choir_alto");   rec ("Tenor", "choir_tenor"); rec ("Bariton", "choir_baritone");
    rec ("Bass Voice", "choir_bass");

    // ---- strings / woodwinds / brass / world
    rec ("Violin 1", "violin_1", 0, 1); rec ("Violin 2", "violin_2", 0, 2); rec ("Violin", "violin_solo"); rec ("Solo Violin", "violin_solo");
    rec ("Geige", "violin_solo"); rec ("Vln1", "violin_1", 0, 1); rec ("1st Violins", "violin_1", 0, 1); rec ("Violin II", "violin_2", 0, 2);
    rec ("Viola", "viola"); rec ("Bratsche", "viola"); rec ("Cello", "cello"); rec ("Violoncello", "cello");
    rec ("Kontrab\xC3\xA4sse", "double_bass"); rec ("Strings", "strings_section"); rec ("Streicher", "strings_section"); rec ("Pizz", "strings_section");
    rec ("Harp", "harp"); rec ("Harfe", "harp");
    rec ("Flute", "flute"); rec ("Fl\xC3\xB6te", "flute"); rec ("Piccolo", "piccolo"); rec ("Oboe", "oboe"); rec ("English Horn", "english_horn");
    rec ("Klarinette", "clarinet"); rec ("Bass Clarinet", "bass_clarinet"); rec ("Contrabassoon", "contrabassoon"); rec ("Alto Sax", "sax_alto");
    rec ("Tenor Sax", "sax_tenor"); rec ("Soprano Sax", "sax_soprano"); rec ("Bari Sax", "sax_baritone"); rec ("Altsax", "sax_alto");
    rec ("Sax", "sax"); rec ("Blockfl\xC3\xB6te", "recorder"); rec ("Pan Flute", "panflute");
    rec ("Trumpet", "trumpet"); rec ("Trompete", "trumpet"); rec ("Tpt", "trumpet"); rec ("Flugelhorn", "flugelhorn"); rec ("French Horn", "horn_french");
    rec ("Posaune", "trombone"); rec ("Bass Trombone", "bass_trombone"); rec ("Tuba", "tuba"); rec ("Euphonium", "euphonium"); rec ("Cornet", "cornet");
    rec ("Brass", "brass_section"); rec ("Horns", "brass_section"); rec ("Bl\xC3\xA4ser", "brass_section");
    rec ("Ukulele", "ukulele"); rec ("Banjo", "banjo"); rec ("Mandoline", "mandolin"); rec ("Bouzouki", "bouzouki"); rec ("Sitar", "sitar");
    rec ("Koto", "koto"); rec ("Oud", "oud"); rec ("Laute", "lute"); rec ("Zither", "zither"); rec ("Dulcimer", "dulcimer"); rec ("Balalaika", "balalaika");
    rec ("Kalimba", "kalimba"); rec ("Steel Drum", "steel_drum"); rec ("Dudelsack", "bagpipe"); rec ("Harmonica", "harmonica");
    rec ("Mundharmonika", "harmonica"); rec ("Didgeridoo", "didgeridoo"); rec ("Erhu", "erhu"); rec ("Shakuhachi", "shakuhachi"); rec ("Duduk", "duduk");

    // ---- not instruments / unknown / exclusions
    rec ("Reverb Return", "?");  rec ("Delay", "?");     rec ("FX Return", "?");  rec ("Click", "?");     rec ("Reference", "?");
    rec ("Audio 1", "?");  rec ("Room", "?");      rec ("Master", "?");     rec ("Chords", "?");    rec ("Padding", "?");
    rec ("Bus", "?");            rec ("Chorus", "?");    rec ("Subgroup", "?");   rec ("Vocal Reverb", "?"); rec ("Snare Verb", "?");

    // ---- arrange(): helpers
    auto idx = [] (const juce::StringArray& names, const char* n) { return names.indexOf (n); };

    {   // band session
        const juce::StringArray names { "Kick", "Snare", "Hihat", "Tom 1", "Tom 2", "Floor Tom", "OH L", "OH R", "Bass DI", "Bass Amp",
                                        "Gtr 1", "Gtr 2", "Piano", "Pad", "Lead Vocal", "Double L", "Double R", "Backing L", "Backing R",
                                        "Strings", "Horns", "Reverb Return", "Mystery" };
        const auto p = arrange (names);
        check (p.size() == (size_t) names.size(), "arrange: eine Platzierung pro Spur", (double) p.size());
        const auto& lead = p[(size_t) idx (names, "Lead Vocal")];
        const auto& kick = p[(size_t) idx (names, "Kick")];
        const auto& bdi = p[(size_t) idx (names, "Bass DI")];
        const auto& bamp = p[(size_t) idx (names, "Bass Amp")];
        const auto& g1 = p[(size_t) idx (names, "Gtr 1")];
        const auto& g2 = p[(size_t) idx (names, "Gtr 2")];
        check (std::abs (lead.pan) < 1.0f && lead.distance < 20.0f, "Band: Lead-Gesang vorn Mitte", lead.distance);
        check (kick.distance > bdi.distance && bdi.distance > lead.distance, "Band: Schlagzeug hinter Bass hinter Gesang", kick.distance);
        check (bdi.monoBass && std::abs (bdi.pan) < 1.0f && kick.monoBass, "Band: Bass und Kick Mitte, Mono-Bass an", bdi.pan);
        check (bdi.pan == bamp.pan && bdi.distance == bamp.distance, "Band: Bass DI und Amp gleiche Position", bdi.pan - bamp.pan);
        check (g1.pan < -30.0f && g2.pan > 30.0f && std::abs (g1.pan + g2.pan) < 0.01f, "Band: Gitarren 1/2 symmetrisch links/rechts", g1.pan + g2.pan);
        check (g2.mirrorInGroup && ! g1.mirrorInGroup, "Band: rechter Partner gespiegelt", 0.0);
        check (g1.group == "Gitarren", "Band: Gruppe Gitarren", 0.0);
        const auto& dl = p[(size_t) idx (names, "Double L")];
        const auto& dr = p[(size_t) idx (names, "Double R")];
        check (dl.pan < 0.0f && dr.pan > 0.0f && std::abs (dl.pan + dr.pan) < 0.01f, "Band: Double L/R symmetrisch", dl.pan);
        const auto& bl = p[(size_t) idx (names, "Backing L")];
        check (bl.distance > lead.distance + 10.0f && bl.pan < 0.0f && bl.group == "Backing Vocals", "Band: Backing hinter dem Lead, breit", bl.distance);
        check (p[(size_t) idx (names, "Hihat")].pan > 0.0f && p[(size_t) idx (names, "Floor Tom")].pan < 0.0f, "Band: Hi-Hat Publikum rechts, Floor Tom links", 0.0);
        check (p[(size_t) idx (names, "Tom 1")].pan > p[(size_t) idx (names, "Tom 2")].pan && p[(size_t) idx (names, "Tom 2")].pan > p[(size_t) idx (names, "Floor Tom")].pan,
               "Band: Toms von Rack nach Floor", 0.0);
        check (p[(size_t) idx (names, "OH L")].pan < 0.0f && p[(size_t) idx (names, "OH R")].pan > 0.0f, "Band: Overhead L/R gegenueber", 0.0);
        check (p[(size_t) idx (names, "Strings")].group == "Streicher" && p[(size_t) idx (names, "Strings")].distance > lead.distance, "Band: Streicher dahinter", 0.0);
        check (p[(size_t) idx (names, "Horns")].group == juce::String::fromUTF8 ("Blechbl\xC3\xA4ser") && p[(size_t) idx (names, "Horns")].radiation >= 4, "Band: Horns = Blechbl\xC3\xA4ser", 0.0);
        check (! p[(size_t) idx (names, "Reverb Return")].known && ! p[(size_t) idx (names, "Mystery")].known, "Band: Return und Unbekanntes known=false", 0.0);
        check (lead.sendPlate > -30.0f && lead.sendPlate < -6.0f && lead.sendRoom > -40.0f, "Band: Lead-Gesang Plate + kurzer Raum", lead.sendPlate);
        check (p[(size_t) idx (names, "Strings")].sendHall > -30.0f, "Band: Streicher Hall-Send", p[(size_t) idx (names, "Strings")].sendHall);
        check (! p[(size_t) idx (names, "Hihat")].monoBass && p[(size_t) idx (names, "Pad")].width > 120.0f, "Band: Pad breit, Hi-Hat kein Mono-Bass", 0.0);
    }

    {   // orchestral session
        const juce::StringArray names { "Violin 1", "Violin 2", "Viola", "Cello", "Kontrabass", "Flute", "Oboe", "Clarinet", "Bassoon",
                                        "Horns", "Trumpet", "Trombone", "Tuba", "Timpani", "Harp", "Percussion" };
        const auto p = arrange (names);
        auto at = [&] (const char* n) -> const Placement& { return p[(size_t) idx (names, n)]; };
        check (at ("Violin 1").pan < at ("Violin 2").pan && at ("Violin 2").pan < at ("Viola").pan && at ("Viola").pan < at ("Cello").pan,
               "Orchester: Vln1 < Vln2 < Viola < Cello (links nach rechts)", at ("Cello").pan);
        check (at ("Kontrabass").pan > at ("Cello").pan && at ("Kontrabass").distance > at ("Cello").distance && at ("Kontrabass").monoBass,
               "Orchester: Kontrabaesse rechts hinten", at ("Kontrabass").pan);
        check (at ("Kontrabass").group == "Streicher", "Orchester: Kontrabass = Streicher", 0.0);
        check (at ("Flute").distance > at ("Violin 1").distance && std::abs (at ("Flute").pan) < 30.0f, "Orchester: Holzblaeser Mitte hinter den Streichern", at ("Flute").distance);
        check (at ("Horns").pan < -30.0f && at ("Horns").distance > 60.0f && at ("Horns").height >= 5.0f, "Orchester: Hoerner links hinten erhoeht", at ("Horns").pan);
        check (at ("Trumpet").pan > 0.0f && at ("Trombone").pan > at ("Trumpet").pan && at ("Tuba").pan > at ("Trombone").pan, "Orchester: Trompete < Posaune < Tuba rechts", at ("Tuba").pan);
        check (at ("Timpani").distance >= 85.0f && std::abs (at ("Timpani").pan) < 10.0f, "Orchester: Pauke hinten Mitte", at ("Timpani").distance);
        check (at ("Harp").pan < -60.0f, "Orchester: Harfe links", at ("Harp").pan);
        check (at ("Violin 1").sendHall > -30.0f && at ("Horns").sendHall > -30.0f, "Orchester: Hall-Sends", at ("Violin 1").sendHall);
    }

    {   // choir session: "Bass" is the bass voice here
        const juce::StringArray names { "Sopran", "Alt", "Tenor", "Bass", "Piano" };
        const auto p = arrange (names);
        check (p[0].pan < p[1].pan && p[1].pan < p[2].pan && p[2].pan < p[3].pan, "Chor: S < A < T < B von links nach rechts", p[3].pan);
        check (p[3].group == "Chor" && ! p[3].monoBass, "Chor: Bass = Bassstimme (Gruppe Chor, kein Mono-Bass)", 0.0);
        check (p[2].distance > p[0].distance && p[3].height > p[0].height, "Chor: hintere Reihe hoeher", p[3].height);
        check (p[0].size >= 30.0f && p[0].sendHall > -30.0f, "Chor: grosse Quelle mit Hall", p[0].size);
    }

    {   // band: bass stays bass guitar; room only with drums
        const auto p = arrange (juce::StringArray { "Bass", "Kick", "Room" });
        check (p[0].monoBass && p[0].icon == 3, "Kontext: Bass in Band = E-Bass", p[0].icon);
        check (p[2].known && p[2].group == "Schlagzeug", "Kontext: Room mit Drums = Drum-Raum", 0.0);
        const auto q = arrange (juce::StringArray { "Room", "Lead Vocal" });
        check (! q[0].known, "Kontext: Room ohne Drums = unbekannt", 0.0);
    }

    {   // drum kit with 12 mics
        const juce::StringArray names { "Kick In", "Kick Out", "Kick Sub", "Snare Top", "Snare Bottom", "HiHat", "Rack Tom", "Floor Tom",
                                        "OH L", "OH R", "Room L", "Room R" };
        const auto p = arrange (names);
        auto at = [&] (const char* n) -> const Placement& { return p[(size_t) idx (names, n)]; };
        bool allGroup = true;
        for (auto& x : p) allGroup = allGroup && x.group == "Schlagzeug" && x.known;
        check (allGroup, "Kit: alle 12 Mikros in Gruppe Schlagzeug", 0.0);
        check (at ("OH L").pan < 0.0f && at ("OH R").pan > 0.0f && std::abs (at ("OH L").pan + at ("OH R").pan) < 0.01f, "Kit: Overheads L/R gegengleich", at ("OH L").pan);
        check (at ("OH R").mirrorInGroup && ! at ("OH L").mirrorInGroup, "Kit: OH R gespiegelt", 0.0);
        check (at ("OH L").height >= 20.0f && at ("OH L").height <= 30.0f, "Kit: Overhead-Hoehe 20..30 Grad", at ("OH L").height);
        check (at ("Room L").pan < at ("OH L").pan && at ("Room R").pan > at ("OH R").pan, "Kit: Raeume breiter als Overheads", at ("Room L").pan);
        check (at ("Room L").distance > at ("OH L").distance && at ("Room L").height > at ("Snare Top").height, "Kit: Raeume weiter hinten und hoeher", at ("Room L").distance);
        check (at ("Room L").pan == -at ("Room R").pan && at ("Room R").mirrorInGroup, "Kit: Raeume gespiegelt", at ("Room L").pan);
        check (at ("Kick In").pan == 0.0f && at ("Kick Out").pan == 0.0f && at ("Kick Sub").pan == 0.0f, "Kit: Kick-Mikros Mitte", 0.0);
        check (at ("Kick In").height < 0.0f && at ("Kick In").monoBass, "Kit: Kick tief, Mono-Bass", at ("Kick In").height);
        const auto& st = at ("Snare Top"); const auto& sb = at ("Snare Bottom");
        check (st.pan == sb.pan && st.distance == sb.distance && st.height == sb.height && st.width == sb.width, "Kit: Snare oben/unten gleiche Position", st.pan - sb.pan);
        check (at ("HiHat").pan > 0.0f && at ("Rack Tom").pan > 0.0f && at ("Floor Tom").pan < 0.0f, "Kit: Hat + Rack rechts, Floor links (Publikumssicht)", at ("HiHat").pan);
        check (at ("Floor Tom").height < 0.0f, "Kit: Floor Tom unter Ohrhoehe", at ("Floor Tom").height);
    }

    {   // unknown names, ride/crash side
        const auto p = arrange (juce::StringArray { "Track 1", "Audio 3", "", "Crash L", "Crash R", "Ride" });
        check (! p[0].known && ! p[1].known && ! p[2].known, "Unbekannte Namen: known=false", 0.0);
        check (p[0].pan == 0.0f && p[0].group.isEmpty(), "Unbekannte Namen: Standardwerte", 0.0);
        check (p[3].pan < 0.0f && p[4].pan > 0.0f && p[5].pan < 0.0f, "Kit: Crash L/R nach Seite, Ride Publikum links", p[3].pan);
    }
}
