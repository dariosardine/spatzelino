#include "InstrumentDb.h"
#include "Keywords.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>

// Design notes
//  - Every profile has keyword lists in the Keywords.h dialect ('a|b|c', a trailing '=' = whole word,
//    a leading '~' = weak generic word that loses against any specific keyword). The best scoring key wins:
//    more words > longer key > whole word; context keys (only valid when the session has drums) rank last.
//  - Stage perspective is the AUDIENCE (listener in front of the stage, 0 % = front, pan + = audience right).
//    A right-handed drummer therefore has the hi-hat, crash and rack tom 1 on the audience RIGHT, ride and
//    floor tom on the audience LEFT; overhead L covers ride / floor tom, overhead R covers hat / crash.
//  - Context (drums present / orchestra / choir) is detected from a first, context free pass over all names.
namespace InstrumentDb
{
namespace
{
using F = Family;
constexpr float OFF = -60.0f;
constexpr const char* gDrums = "Schlagzeug";
constexpr const char* gPerc = "Percussion";
constexpr const char* gOrchPerc = "Orchester-Schlagwerk";
constexpr const char* gStrings = "Streicher";
constexpr const char* gWood = "Holzbl\xC3\xA4ser";
constexpr const char* gBrass = "Blechbl\xC3\xA4ser";
constexpr const char* gChoir = "Chor";
constexpr const char* gBacking = "Backing Vocals";
constexpr const char* gGtr = "Gitarren";
constexpr const char* gKeys = "Keys";
constexpr const char* gSynth = "Synths";
constexpr const char* gFx = "Effekte";

// mode: 0 = pair mirrors around the centre (+-|pan|), 1 = like 0 but a lone track sits in the centre (OH, room),
//       2 = duplicates cluster around their own base position (+-pair, default 10)
struct Def
{
    Profile p;
    const char* keys;
    const char* notKeys;
    const char* ctxKeys;     // only valid when the session contains drums
    float pair;              // half spread of a pair (0 = use |pan|)
    int mode;
};

const std::vector<Def>& defs()
{
    static const std::vector<Def> d = {
    // ------------------------------------------------------------------ drums (group Schlagzeug)
    { { "kick_in", "Kick (innen)", F::drums, 4, gDrums, 0, 72, -8, 100, 3, 8, -30, OFF, OFF, OFF, true, true },
      "kick in|kickin|kick inside|kick inner|kick innen|kick drum in|kickdrum in|kick drum inside|bd in|bdin|kik in|kck in|kick inn|bassdrum in|bass drum in|bassdrum innen|bass drum inside|kick i=", "", "", 0, 0 },
    { { "kick_out", "Kick (au\xC3\x9F" "en)", F::drums, 4, gDrums, 0, 71, -8, 100, 3, 8, -30, OFF, OFF, OFF, true, true },
      "kick out|kickout|kick outside|kick outer|kick aussen|kick au\xC3\x9F" "en|kick drum out|kickdrum out|bd out|bdout|kik out|kck out|bassdrum out|bass drum out|kick resonant|kick reso|kick res|kick front|kick o=", "", "", 0, 0 },
    { { "kick_sub", "Sub-Kick", F::drums, 4, gDrums, 0, 72, -9, 100, 3, 8, OFF, OFF, OFF, OFF, true, true },
      "subkick|sub kick|kick sub|kicksub|sub kik|subkik|bd sub|bdsub|kick subharmonic|kick sub mic|ns10|kick ns10|kick speaker|speaker kick", "", "", 0, 0 },
    { { "kick_sample", "Kick (Sample)", F::drums, 4, gDrums, 0, 72, -8, 100, 3, 8, -30, OFF, OFF, OFF, true, false },
      "kick sample|kick samples|kick trigger|kick trig|kick smpl|kick sampled|kick layer|sample kick|trigger kick|trig kick|808 kick|909 kick|kick 808|kick 909|electronic kick|e kick|ekick|kick synth|synth kick|kick click|bd sample|bd trigger|kick replace|kick replacement|kick rep|bd 808|bd 909", "", "", 0, 0 },
    { { "kick", "Kick", F::drums, 4, gDrums, 0, 72, -8, 100, 3, 8, -28, OFF, OFF, OFF, true, true },
      "kick|kik=|kck|bd=|bassdrum|bass drum|bassdr|bass drm|kickdrum|kick drum|fussmaschine|fu\xC3\x9Fmaschine|bdrum|bd drum|kicks=|bassdrum 1", "", "", 0, 0 },
    { { "snare_top", "Snare oben", F::drums, 4, gDrums, 0, 74, 0, 100, 3, 6, -20, OFF, -26, OFF, false, true },
      "snare top|snare t|snaretop|snare up|snareup|snare oben|snare over|snare batter|snr top|snr up|snr t|sn top|sn up|sn t|top snare|up snare|oben snare|snare drum top|snare drum up|snare-top|sd top|sd up|snare o=|snare close|snare close mic|snare 57 top", "", "", 0, 0 },
    { { "snare_bottom", "Snare unten", F::drums, 4, gDrums, 0, 74, 0, 100, 3, 6, -24, OFF, -28, OFF, false, true },
      "snare bottom|snare bot|snare btm|snare btn|snare down|snare dn|snare b|snare u|snare unten|snare under|snare underneath|snare underside|snare resonant|snare reso|snare res|snare bott|bottom snare|down snare|unten snare|snarebottom|snarebot|snarebtm|snaredown|snr bottom|snr bot|snr btm|snr down|snr b|snr dn|sn bottom|sn bot|sn btm|sn down|sn b|sn dn|snare drum bottom|snare drum down|sd bottom|sd down|sd bot|snare 57 bottom|snare bottom mic", "", "", 0, 0 },
    { { "snare", "Snare", F::drums, 4, gDrums, 0, 74, 0, 100, 3, 6, -20, OFF, -26, OFF, false, true },
      "snare|snr|sn=|snaredrum|snare drum|caisse claire|snares=|snare sample|snare trigger|snare trig|snare smpl|909 snare|808 snare|snare 808|snare 909|snare layer|snare replace|snare sampled|sn sample|snare mic", "", "", 0, 0 },
    { { "rimshot", "Rimshot", F::drums, 4, gDrums, 0, 74, 1, 100, 3, 5, -22, OFF, -30, OFF, false, true },
      "rimshot|rim shot|rimshots=|sidestick|side stick|rim click|rimclick|cross stick|crossstick|rim=|rims=|rim hit|rim sample|stick click|rimsh", "", "", 0, 0 },
    { { "clap", "Clap", F::drums, 4, gDrums, 0, 74, 2, 120, 2, 6, -24, OFF, -16, OFF, false, false },
      "clap|claps=|handclap|handclaps|hand clap|hand claps|clapping|klatschen|klatsch|clap stack|clap layer|clp=", "", "", 0, 0 },
    { { "snap", "Fingerschnipsen", F::drums, 4, gDrums, 0, 74, 2, 100, 2, 4, OFF, OFF, -20, OFF, false, false },
      "snap|snaps=|finger snap|finger snaps|fingersnap|schnipsen|schnipp|schnips|snp=", "", "", 0, 0 },
    { { "hihat", "Hi-Hat", F::drums, 4, gDrums, 14, 76, 6, 100, 2, 4, -28, OFF, OFF, OFF, false, true },
      "hihat|hi hat|hi-hat|hihats|hi hats|hh=|hhs=|hat|hats=|open hat|closed hat|open hh|closed hh|hat open|hat closed|hat top|hat bottom|hat close|hat bot|hat btm|ohh=|chh=|hat mic|hats mic|808 hat|909 hat|hat 808|hat 909|hat sample|hat trigger", "", "", 0, 0 },
    { { "tom_rack", "Rack Tom", F::drums, 4, gDrums, 6, 74, 2, 100, 3, 8, -22, OFF, OFF, OFF, false, true },
      "rack tom|racktom|rack toms|racktoms|tom rack|high tom|hightom|hi tom|hitom|tom high|tom hi|mid tom|midtom|tom mid|small tom|tom small|hohe tom|hoher tom|hochtom|~rack=", "", "", 0, 0 },
    { { "tom_floor", "Floor Tom", F::drums, 4, gDrums, -16, 74, -5, 100, 3, 10, -22, OFF, OFF, OFF, false, true },
      "floor tom|floortom|floor toms|ft=|fts=|tom floor|low tom|lowtom|lo tom|lotom|tom low|tom lo|bass tom|basstom|tom bass|stand tom|standtom|bodentom|boden tom|tom tief|tiefe tom|stehtom|~floor", "", "", 0, 0 },
    { { "tom_bus", "Toms (Stereo)", F::drums, 4, gDrums, 0, 74, 0, 140, 3, 25, -22, OFF, OFF, OFF, false, true },
      "toms=|tom bus|toms bus|tom stereo|toms stereo|tom group|toms group|tom mix|toms mix|tom sum|toms sum|alle toms|all toms", "", "", 0, 0 },
    { { "tom", "Tom", F::drums, 4, gDrums, 6, 74, 2, 100, 3, 8, -22, OFF, OFF, OFF, false, true },
      "tom|tomtom|tom tom|tom mic|tom sample|tom trigger", "tomato|tomorrow|tommy", "", 0, 0 },
    { { "ride", "Ride", F::drums, 4, gDrums, -35, 75, 14, 100, 2, 8, -26, OFF, OFF, OFF, false, true },
      "ride|rides=|ride cymbal|ridecymbal|ride bell|ride bow|ride cym", "", "", 0, 0 },
    { { "crash", "Crash", F::drums, 4, gDrums, 30, 76, 16, 100, 2, 8, -26, OFF, OFF, OFF, false, true },
      "crash|crashes=|crash cymbal|crashcymbal|crash cym|crash cymb", "", "", 0, 0 },
    { { "china", "China", F::drums, 4, gDrums, -48, 76, 15, 100, 2, 8, -26, OFF, OFF, OFF, false, true },
      "china|chinese cymbal|china cymbal|chinacymbal", "", "", 0, 0 },
    { { "splash", "Splash", F::drums, 4, gDrums, 40, 76, 16, 100, 2, 6, -26, OFF, OFF, OFF, false, true },
      "splash|splashes=|splash cymbal|splashcymbal|splash cym", "", "", 0, 0 },
    { { "stack", "Stack-Becken", F::drums, 4, gDrums, 46, 76, 14, 100, 2, 6, -26, OFF, OFF, OFF, false, true },
      "cymbal stack|effects cymbal|effect cymbal|fx cymbal|stacker|stack cymbal|trash stack|oriental trash", "", "stack=|stacks=", 0, 0 },
    { { "cymbal", "Becken", F::drums, 4, gDrums, 20, 76, 14, 100, 2, 8, -26, OFF, OFF, OFF, false, true },
      "cymbal|cymbals|cymbl|cym=|cyms=|cymb=|becken|beckenmikro", "", "", 0, 0 },
    { { "overhead", "Overhead", F::drums, 4, gDrums, -60, 70, 25, 100, 2, 30, -26, OFF, OFF, OFF, false, true },
      "overhead|overheads|oh=|ohs=|ovh|ovhd|ohead|over head|overhead mic|oh mic|ohl=|ohr=|ovhl=|ovhr=|ovl=|ovr=|drum oh|dr oh|kit oh", "", "", 0, 1 },
    { { "overhead_stereo", "Overheads (Stereo)", F::drums, 4, gDrums, 0, 70, 25, 160, 2, 40, -26, OFF, OFF, OFF, false, true },
      "overheads=|ohs=|oh stereo|oh st|oh bus|oh mix|overhead stereo|overheads stereo|stereo oh|stereo overhead|stereo overheads|oh sum|oh summe|overhead bus|overhead mix", "", "", 0, 0 },
    { { "room", "Raum (Drums)", F::drums, 4, gDrums, -85, 84, 12, 100, 1, 50, OFF, OFF, OFF, OFF, false, true },
      "drum room|drums room|kit room|room mic|room mics|drumraum|schlagzeug raum|schlagzeugraum|drum amb|kit amb|drum ambience|drum ambient|drums amb|raummikro|raummikrofon|roommic|roommics|dr room|drm room|kit ambience|kit ambient|drum ambi|drum rooms|room close|close room|near room|room near|rooms=|raummikros=", "reverb|verb=",
      "room|raum|amb=|ambience|ambient|ambi=|ambiance|ambis=|raeume", 0, 1 },
    { { "room_mono", "Raum mono", F::drums, 4, gDrums, 0, 82, 10, 100, 1, 50, OFF, OFF, OFF, OFF, false, true },
      "mono room|room mono|mono rooms|mono amb|amb mono|mono ambience|mono ambient|room mid|mid room|center room|centre room|room center|room centre", "", "", 0, 0 },
    { { "room_far", "Raum (weit)", F::drums, 4, gDrums, -95, 95, 15, 100, 1, 60, OFF, OFF, OFF, OFF, false, true },
      "far room|room far|farroom|far rooms|distant room|room distant|far amb|amb far|far ambience|far ambient|distance room|room distance|hall mic|far mic|far mics|distant mic|far field|room back|back room|rear room|room rear", "", "", 0, 1 },
    { { "drum_trash", "Trash-Raum", F::drums, 4, gDrums, 0, 80, 8, 100, 1, 40, OFF, OFF, OFF, OFF, false, true },
      "trash|trash mic|trash room|trashmic|crush|crushed room|crush room|room crush|room trash|crushed|smash room|smash mic|room smash|smash=|parallel room|comp room|room comp|compressed room|room compressed|crushed drums|trash drums|trash comp|room crushed|mono trash", "", "", 0, 0 },
    { { "drum_bus", "Drum-Bus (Kit)", F::drums, 4, gDrums, 0, 74, 6, 130, 2, 40, -24, OFF, OFF, OFF, false, false },
      "drum bus|drums bus|drumbus|drum buss|drums buss|drum mix|drums mix|drum stem|drums stem|drum sum|drums sum|drum summe|drumsumme|drums summe|schlagzeug bus|schlagzeug summe|schlagzeug mix|dr bus|drm bus|drums stereo|drum stereo|drum kit|kit bus|kit mix|kit stereo|full kit|drum group|drums group|drum gruppe|drums gruppe|drum sub|drums sub|drum submix|drums submix|schlagzeug gruppe|~drumkit|~drumset|~drums|~drum=|~schlagzeug|~kit=|~battery|~batterie", "", "", 0, 0 },
    { { "drum_sample", "Drum-Samples", F::drums, 4, gDrums, 0, 74, 2, 100, 3, 8, -24, OFF, OFF, OFF, false, false },
      "drum sample|drum samples|drums sample|drums samples|drum trigger|drums trigger|drum trig|drumsample|kit sample|kit trigger|trigger|triggers=|trig=|trigs=|drum smpl|drum layer|drum layers|drum replacement|drum replace|samples drums|sample drums|drum one shot|drum oneshot|drum hits|drum hit", "", "", 0, 0 },
    { { "drum_machine", "Drumcomputer", F::drums, 4, gDrums, 0, 74, 2, 120, 2, 8, -26, OFF, OFF, OFF, false, false },
      "drum machine|drum computer|drumcomputer|drummachine|909|tr 808|tr 909|linndrum|linn drum|lm 1|mpc|beats=|beat=|drum loop|drum loops|drumloop|drumloops|perc loop|perc loops|top loop|top loops|breakbeat|breakbeats|break beat|amen break|amen=|beat machine|groovebox|groove box|sp404|sp 404|elektron|digitakt|machinedrum|rhythm machine|rhythm box|rhythmbox|dr55|cr78|e drum|edrum|electronic drums|electronic drum|electro drums|drumpad|drum pad|drum pads|octapad", "", "", 0, 0 },

    // ------------------------------------------------------------------ percussion (group Percussion)
    { { "shaker", "Shaker", F::percussion, 9, gPerc, -42, 62, 3, 100, 1, 4, -24, OFF, -30, OFF, false, false },
      "shaker|shakers=|shake=|egg shaker|eggshaker|egg shake|ganza|shekere|chocalho|rasseln|rassel|rattle|rattles=|seed shaker|shkr=|shk=|sch\xC3\xBCttelrohr|schuettelrohr|tube shaker", "", "", 0, 0 },
    { { "tambourine", "Tamburin", F::percussion, 9, gPerc, 30, 62, 3, 100, 1, 4, -24, OFF, -28, OFF, false, false },
      "tambourine|schellenkranz|schellenkr\xC3\xA4nze|tamb=|tambs=|tambourin|tamburin|tambourines|tamburine|pandero|riq|tambo=", "", "", 0, 0 },
    { { "sleigh_bells", "Schlittenglocken", F::percussion, 9, gPerc, 36, 62, 3, 100, 1, 4, -24, OFF, -28, OFF, false, false },
      "sleigh bell|sleigh bells|sleighbells|sleighbell|schlittenglocken|schlittenschellen|jingle bells|jingle bell|jingles=|jingle=|schellen=|schellenbaum", "", "", 0, 0 },
    { { "conga", "Conga", F::percussion, 9, gPerc, 46, 62, 4, 100, 1, 6, -22, OFF, -30, OFF, false, false },
      "conga|congas|conga drum|tumba=|tumbadora|quinto=", "", "", 0, 0 },
    { { "bongo", "Bongo", F::percussion, 9, gPerc, 40, 62, 4, 100, 1, 5, -22, OFF, -30, OFF, false, false },
      "bongo|bongos|bongo drums|bong\xC3\xB3", "", "", 0, 0 },
    { { "cajon", "Cajon", F::percussion, 9, gPerc, 14, 66, 0, 100, 2, 6, -22, OFF, -30, OFF, false, false },
      "cajon|caj\xC3\xB3n|cajones=|kistentrommel|cajon snare|cajon bass", "", "", 0, 0 },
    { { "djembe", "Djembe", F::percussion, 9, gPerc, 38, 64, 2, 100, 1, 6, -22, OFF, -30, OFF, false, false },
      "djembe|jembe|djemb\xC3\xA9|dunun|dundun|doundoun|djun djun|talking drum|talkingdrum|african drum|african drums|bata=|batas=", "", "", 0, 0 },
    { { "cowbell", "Kuhglocke", F::percussion, 9, gPerc, 22, 66, 5, 100, 1, 3, -24, OFF, -30, OFF, false, false },
      "cowbell|cow bell|cowbells|cencerro|almglocke|kuhglocke|kuhglocken", "", "", 0, 0 },
    { { "woodblock", "Woodblock", F::percussion, 9, gPerc, -28, 66, 4, 100, 1, 3, -24, OFF, -30, OFF, false, false },
      "woodblock|wood block|woodblocks|temple block|temple blocks|templeblock|templeblocks|holzblock|holzbl\xC3\xB6" "cke|holzbloecke|tick tock", "", "", 0, 0 },
    { { "triangle", "Triangel", F::percussion, 9, gPerc, 38, 68, 6, 100, 1, 3, -24, OFF, -28, OFF, false, false },
      "triangle|triangel|triangles=|trngl=", "", "", 0, 0 },
    { { "guiro", "G\xC3\xBCiro", F::percussion, 9, gPerc, -36, 64, 4, 100, 1, 4, -24, OFF, -30, OFF, false, false },
      "guiro|g\xC3\xBCiro|guiros=|scraper|scrapers=|reco-reco|reco reco|recoreco|ratchet|ratsche|washboard|waschbrett", "", "", 0, 0 },
    { { "cabasa", "Cabasa", F::percussion, 9, gPerc, -30, 64, 4, 100, 1, 3, -24, OFF, -30, OFF, false, false },
      "cabasa|cabasas=|afuche|afuch\xC3\xA9|caba\xC3\xA7" "a", "", "", 0, 0 },
    { { "maracas", "Maracas", F::percussion, 9, gPerc, -44, 62, 3, 100, 1, 4, -24, OFF, -30, OFF, false, false },
      "maracas|maraca|marakas|marracas", "", "", 0, 0 },
    { { "claves", "Claves", F::percussion, 9, gPerc, 24, 64, 4, 100, 1, 3, -24, OFF, -30, OFF, false, false },
      "claves|clave|rhythm sticks|rhythmsticks", "", "", 0, 0 },
    { { "timbales", "Timbales", F::percussion, 9, gPerc, 34, 64, 5, 100, 1, 8, -22, OFF, -30, OFF, false, false },
      "timbales|timbale|timbalitos|timbal=", "", "", 0, 0 },
    { { "agogo", "Agog\xC3\xB4", F::percussion, 9, gPerc, 28, 66, 5, 100, 1, 3, -24, OFF, -30, OFF, false, false },
      "agogo|ag\xC3\xB4g\xC3\xB4|agogos=|agogo bell|agogo bells|gankogui", "", "", 0, 0 },
    { { "udu", "Udu", F::percussion, 9, gPerc, -26, 62, 0, 100, 1, 6, -22, OFF, -30, OFF, false, false },
      "udu=|udu drum|udu pot|clay pot|clay drum|pot drum", "", "", 0, 0 },
    { { "darbuka", "Darbuka", F::percussion, 9, gPerc, -22, 62, 2, 100, 1, 5, -22, OFF, -30, OFF, false, false },
      "darbuka|darbouka|doumbek|dumbek|derbake|derbouka|darabukka|tarabuka|goblet drum|goblet=|tombak|tonbak|zarb=", "", "", 0, 0 },
    { { "tabla", "Tabla", F::percussion, 9, gPerc, -18, 62, 2, 100, 1, 6, -22, OFF, -30, OFF, false, false },
      "tabla|tablas=|bayan=|dayan=|dhol=|dholak|dholki|mridangam|pakhawaj|ghatam|kanjira|khol=", "", "", 0, 0 },
    { { "frame_drum", "Rahmentrommel", F::percussion, 9, gPerc, 16, 60, 0, 100, 1, 8, -22, OFF, -30, OFF, false, false },
      "frame drum|framedrum|hand drum|handdrum|bodhran|bodhr\xC3\xA1n|bodran|pandeiro|bendir|tambor=|tamburello|buben=|handtrommel|rahmentrommel|schamanentrommel|shaman drum|shamanic drum|surdo|surdos=|repinique|repique|tamborim|caixa=|cuica|cu\xC3\xAD" "ca|zabumba|bombo=|bombo leguero", "", "", 0, 0 },
    { { "handpan", "Handpan", F::percussion, 9, gPerc, -30, 58, 0, 100, 1, 6, -22, OFF, -24, OFF, false, false },
      "handpan|hand pan|hang drum|hangdrum|hang=|hangs=|hang pan|rav vast|ravvast|tongue drum|tongue drums|tank drum|tankdrum|handpans=|pantam|singing bowl|singing bowls|klangschale|klangschalen|tibetan bowl|tibetan bowls|crystal bowl|crystal bowls|sound bowl", "", "", 0, 0 },
    { { "chimes", "Glockenspiel (Wind)", F::percussion, 9, gPerc, -48, 70, 8, 100, 1, 6, -24, OFF, -24, OFF, false, false },
      "chimes=|chime=|wind chime|wind chimes|windchime|windchimes|windspiel|bar chimes|bar chime|koshi|koshis=|bells=|bell=|church bell|church bells|kirchenglocke|kirchenglocken", "", "", 0, 0 },
    { { "mark_tree", "Mark Tree", F::percussion, 9, gPerc, 50, 70, 8, 100, 1, 4, -24, OFF, -24, OFF, false, false },
      "mark tree|marktree|bell tree|belltree|chime tree|chimetree|shell tree|shelltree|tree chimes", "", "", 0, 0 },
    { { "stomp", "Stomp", F::percussion, 9, gPerc, 0, 66, -2, 100, 1, 8, -24, OFF, -30, OFF, false, false },
      "stomp|stomps=|foot stomp|footstomp|foot stomps|stamp=|stamps=|stampfen|body perc|body percussion|bodyperc", "", "", 0, 0 },
    { { "perc", "Percussion", F::percussion, 9, gPerc, 30, 62, 4, 100, 1, 6, -24, OFF, -30, OFF, false, false },
      "perc|percs=|percussion|percussions=|percussionist|schlagwerk|schlagwerker|latin perc|hand perc|hand percussion|handpercussion|world perc|ethnic perc|ethno perc|small perc|percus=|prc=|vibraslap|vibra slap|flexatone|flexat\xC3\xB3n|quijada|jawbone|slapstick|peitsche|anvil|amboss|brake drum|bremstrommel|log drum|slit drum|slit drums|logdrum|boomwhackers|boomwhacker|sistrum|castanets|kastagnetten|kastagnette|castanet|finger cymbals|fingercymbals|zills=|tingsha", "", "", 0, 0 },

    // ------------------------------------------------------------------ orchestral percussion
    { { "timpani", "Pauke", F::orchestralPerc, 9, gOrchPerc, 0, 88, 10, 100, 2, 12, OFF, -12, OFF, OFF, true, false },
      "timpani|timpano|timpanis=|pauke|pauken|timp=|timps=|kettledrum|kettle drum|kettledrums", "", "", 0, 0 },
    { { "orch_bass_drum", "Gro\xC3\x9F" "e Trommel", F::orchestralPerc, 9, gOrchPerc, 18, 92, 8, 100, 2, 10, OFF, -12, OFF, OFF, true, false },
      "orchestral bass drum|orch bass drum|bass drum orch|gran cassa|grancassa|grosse trommel|gro\xC3\x9F" "e trommel|concert bass drum|orch bd|bass drum concert|orchestra bass drum", "", "", 0, 0 },
    { { "orch_snare", "Kleine Trommel", F::orchestralPerc, 9, gOrchPerc, -15, 92, 8, 100, 3, 6, OFF, -14, OFF, OFF, false, false },
      "orchestral snare|orch snare|snare orch|kleine trommel|side drum|military snare|marching snare|orchestra snare|snare concert|concert snare", "", "", 0, 0 },
    { { "orch_cymbals", "Becken (Orchester)", F::orchestralPerc, 9, gOrchPerc, 8, 93, 10, 100, 2, 6, OFF, -14, OFF, OFF, false, false },
      "orchestral cymbals|orch cymbals|cymbals orch|clash cymbals|suspended cymbal|sus cym|sus cymbal|susp cymbal|piatti|becken orchester|orchester becken|orchestra cymbals|crash cymbals", "", "", 0, 0 },
    { { "gong", "Gong / Tam-Tam", F::orchestralPerc, 9, gOrchPerc, 30, 96, 12, 100, 1, 10, OFF, -10, OFF, OFF, false, false },
      "gong|gongs=|tam tam|tamtam|tam-tam|gongs", "", "", 0, 0 },
    { { "glockenspiel", "Glockenspiel", F::orchestralPerc, 9, gOrchPerc, -30, 90, 8, 100, 2, 5, OFF, -14, OFF, OFF, false, false },
      "glockenspiel|glock=|glocken=|crotales|lyra=|metallophon|bell lyre|orchestra bells", "", "", 0, 0 },
    { { "xylophone", "Xylophon", F::orchestralPerc, 9, gOrchPerc, -38, 90, 8, 100, 2, 5, OFF, -14, OFF, OFF, false, false },
      "xylophone|xylophon|xylo=|xylos=|xylofon", "", "", 0, 0 },
    { { "marimba", "Marimba", F::orchestralPerc, 9, gOrchPerc, -22, 90, 6, 100, 2, 8, OFF, -14, OFF, OFF, false, false },
      "marimba|marimbas=|marimbaphone", "", "", 0, 0 },
    { { "vibraphone", "Vibraphon", F::orchestralPerc, 9, gOrchPerc, -26, 90, 6, 100, 2, 7, -24, -14, OFF, OFF, false, false },
      "vibraphone|vibraphon|vibes=|vibe=|vibrafon|vibraphon", "", "", 0, 0 },
    { { "tubular_bells", "R\xC3\xB6hrenglocken", F::orchestralPerc, 9, gOrchPerc, 40, 95, 12, 100, 2, 8, OFF, -10, OFF, OFF, false, false },
      "tubular bell|tubular bells|r\xC3\xB6hrenglocken|roehrenglocken|rohrenglocken|tubular chimes|tubular chime|orchestra chimes|orchestral chimes|concert chimes|tubularbell|tubularbells|r\xC3\xB6hrenglocke", "", "", 0, 0 },

    // ------------------------------------------------------------------ bass
    { { "bass_electric", "E-Bass", F::bass, 3, nullptr, 0, 62, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "bass|bassgitarre|bass guitar|e bass|ebass|e-bass|electric bass|elektrobass|el bass|bassguitar|bg=|bassist|fretless|picked bass|finger bass|slap bass|precision|jazz bass|jbass|pbass|bass gtr|bass git|bassgtr|e-bass", "drum|kick|trommel|clarinet|klarinette|voice|stimme", "", 0, 0 },
    { { "bass_di", "Bass DI", F::bass, 3, nullptr, 0, 62, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "bass di|di bass|bass direct|bass line in|bass dibox|ebass di|e bass di|bass guitar di|bass gtr di|bass d i|bass di box|direct bass", "", "", 0, 0 },
    { { "bass_amp", "Bass-Amp", F::bass, 3, nullptr, 0, 62, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "bass amp|amp bass|bass cab|bass cabinet|bass mic|bass amp mic|bass combo|ampeg|bass speaker|bass box|bassamp|bass cab mic", "", "", 0, 0 },
    { { "bass_upright", "Kontrabass", F::bass, 3, nullptr, 0, 60, 0, 100, 2, 6, -24, -26, OFF, OFF, true, false },
      "upright bass|uprightbass|kontrabass|contrabass|contra bass|kontra bass|stehbass|standbass|acoustic bass|akustikbass|akustischer bass|double bass|doublebass|string bass|bull fiddle|kb=|cb=|~upright", "", "", 0, 0 },
    { { "double_bass", "Kontrab\xC3\xA4sse", F::strings, 6, gStrings, 68, 50, 0, 100, 2, 35, -26, -14, OFF, OFF, true, false },
      "basses=|b\xC3\xA4sse=|baesse=|bass section|double basses|contrabasses|kontrab\xC3\xA4sse|kontrabaesse|bassi=|contrabassi|cb section", "", "", 0, 2 },
    { { "bass_synth", "Synth-Bass", F::bass, 3, nullptr, 0, 62, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "synth bass|bass synth|synthbass|bass syn|moog bass|analog bass|mini bass|bassline synth|seq bass|bass seq|reese|bass arp", "", "", 0, 0 },
    { { "bass_sub", "Sub-Bass", F::bass, 3, nullptr, 0, 64, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "sub bass|subbass|sub=|bass sub|subs=|sub harmonic|lowend|low end", "kick|snare|bus|group|gruppe|mix|stem|master|summe|aux", "", 0, 0 },
    { { "bass_808", "808-Bass", F::bass, 3, nullptr, 0, 64, 0, 100, 3, 5, OFF, OFF, OFF, OFF, true, false },
      "808|808 bass|bass 808|808bass|808s=|808 sub|sub 808|sliding 808", "kick|snare|snr|hat|hh|clap|perc|tom|cymbal|crash|ride|rim|snap|cowbell|conga|shaker", "", 0, 0 },

    // ------------------------------------------------------------------ guitars
    { { "gtr_electric", "E-Gitarre", F::guitar, 2, gGtr, -60, 52, 0, 100, 3, 5, -24, OFF, -26, OFF, false, false },
      "gtr|guitar|gitarre|git=|egit|e git|e gitarre|egitarre|e-gitarre|electric guitar|elektrogitarre|el gitarre|gitarren|guitars|gtrs|guit|guitare|chitarra|gtr=|elec gtr|eg=|e guitar|el gtr|dist gtr|distortion guitar|clean gtr|clean guitar|crunch guitar|power chords|powerchords|chug|chugs", "", "", 0, 0 },
    { { "gtr_rhythm", "Rhythmusgitarre", F::guitar, 2, gGtr, -65, 52, 0, 100, 3, 5, -24, OFF, -26, OFF, false, false },
      "rhythm gtr|rhythm guitar|rhy gtr|rhy guitar|rhythmus gitarre|rhythmusgitarre|rhythmusgit|rhythm git|rhythm gt|rhm gtr|rhm guitar|rtm gtr|rhythm gitarre|gitarre rhythmus|gtr rhythmus|rhythmus gtr|rhythmus guitar|~rhythm|rhy=", "", "", 0, 0 },
    { { "gtr_lead", "Lead-Gitarre", F::guitar, 2, gGtr, 12, 42, 0, 100, 3, 5, -26, OFF, -22, -26, false, false },
      "lead e guitar|lead e gitarre|lead egitarre|lead eguitar|solo e guitar|solo e gitarre|lead electric|lead gtr|lead guitar|lead git|lead gitarre|leadgitarre|leadguitar|leadgtr|solo gtr|solo guitar|solo gitarre|solo git|gtr solo|guitar solo|gitarre solo|gtr lead|guitar lead|gitarre lead|lead egit|egit lead|egit solo|solo egit|gtr melody|licks=", "", "", 0, 0 },
    { { "gtr_acoustic", "Akustikgitarre", F::guitar, 2, gGtr, -45, 48, 0, 100, 2, 6, -20, -26, OFF, OFF, false, false },
      "acoustic guitar|acoustic gtr|acoustic git|acoustic gitarre|akustik gitarre|akustikgitarre|akustikgit|ac gtr|ac guitar|ag=|a gtr|a guitar|a gitarre|akustik git|steel string|steelstring|westerngitarre|western gitarre|western guitar|western gtr|dreadnought|folk guitar|strum guitar|acoustic strum|akustische gitarre|~acoustic|~akustik|~akkustik", "", "", 0, 0 },
    { { "gtr_classical", "Konzertgitarre", F::guitar, 2, gGtr, 25, 40, 0, 100, 2, 5, -22, -20, OFF, OFF, false, false },
      "nylon|klassik gitarre|klassikgitarre|konzertgitarre|konzert gitarre|classical guitar|classical gtr|classic guitar|spanish guitar|flamenco|konzertgit|klassische gitarre|akustik nylon|requinto", "", "", 0, 0 },
    { { "gtr_12", "12-saitige Gitarre", F::guitar, 2, gGtr, -55, 52, 0, 100, 2, 6, -22, -28, -26, OFF, false, false },
      "12 string|12string|12 saiter|12 saitige|twelve string|12 str|12 string guitar|12 st gtr|12str=|12 string gtr|12 saitig", "", "", 0, 0 },
    { { "gtr_slide", "Slide-Gitarre", F::guitar, 2, gGtr, 35, 50, 0, 100, 3, 5, -24, -26, -24, OFF, false, false },
      "slide gtr|slide guitar|slide git|slide gitarre|slidegitarre|bottleneck|dobro|resonator|resonator guitar|~slide=", "", "", 0, 0 },
    { { "gtr_pedalsteel", "Pedal Steel", F::guitar, 2, gGtr, 40, 50, 0, 100, 3, 6, -26, -16, -22, OFF, false, false },
      "pedal steel|pedalsteel|pedal steel guitar|steel guitar|steel gtr|pedal steel gtr|psteel|ped steel|steelgitarre|steel git|lap steel|lapsteel", "", "", 0, 0 },
    { { "gtr_baritone", "Bariton-Gitarre", F::guitar, 2, gGtr, -50, 52, 0, 100, 3, 5, -24, OFF, -26, OFF, false, false },
      "baritone guitar|baritone gtr|bari gtr|bari guitar|bariton gitarre|baritongitarre|bari git|baritone git|baritonegtr", "", "", 0, 0 },
    { { "gtr_di", "Gitarre DI", F::guitar, 2, gGtr, -60, 52, 0, 100, 3, 5, -20, OFF, -22, OFF, false, false },
      "gtr di|guitar di|gitarre di|git di|egit di|di gtr|di guitar|di gitarre|direct gtr|direct guitar|gtr direct|guitar direct|gtr line|guitar line|gtr clean di|reamp|re amp|reamped|reamp gtr|dry gtr|dry guitar", "", "", 0, 0 },
    { { "gtr_amp", "Gitarren-Amp", F::guitar, 2, gGtr, -60, 52, 0, 100, 3, 5, -24, OFF, -26, OFF, false, false },
      "gtr amp|guitar amp|gitarre amp|git amp|egit amp|amp gtr|amp guitar|amp gitarre|gtr cab|guitar cab|gtr cabinet|guitar cabinet|gitarre cab|git cab|gtr mic|guitar mic|gitarre mic|git mic|gtr sm57|gtr 57|gtr 421|gtr amp mic|amp mic|cab mic|amp sim|ampsim|cab=|marshall|fender amp|vox amp|orange amp|cabinet|cab close|cab far|gtr close|gtr far|gtr ribbon|gtr 609|gtr e906|~amp=", "", "", 0, 0 },

    // ------------------------------------------------------------------ keys
    { { "piano", "Klavier", F::keys, 5, gKeys, -32, 45, 0, 115, 2, 10, -22, -24, OFF, OFF, false, false },
      "piano|klavier|pno=|pianos=|pianoforte|pf=|piano mic", "", "", 45, 0 },
    { { "piano_grand", "Fl\xC3\xBCgel", F::keys, 5, gKeys, -35, 45, 2, 120, 2, 15, -22, -22, OFF, OFF, false, false },
      "fl\xC3\xBCgel|fluegel|flugel|grand piano|grand=|grandpiano|steinway|b\xC3\xB6sendorfer|concert grand|baby grand|piano grand|piano fl\xC3\xBCgel|klavier fl\xC3\xBCgel", "", "", 45, 0 },
    { { "piano_upright", "Klavier (Upright)", F::keys, 5, gKeys, -30, 44, 0, 100, 2, 10, -22, -26, OFF, OFF, false, false },
      "upright piano|upright pno|piano upright|uprightpiano|klavier upright|honky tonk|honkytonk|tack piano|pianino|wandklavier", "", "", 40, 0 },
    { { "piano_high", "Klavier (hoch)", F::keys, 5, gKeys, 35, 45, 0, 100, 2, 10, -22, -24, OFF, OFF, false, false },
      "piano high|piano hi|piano rh|piano right hand|piano r hand|piano top|piano treble|piano upper|klavier hoch|klavier rechte hand|klavier rh|piano oben|piano diskant", "", "", 0, 0 },
    { { "piano_low", "Klavier (tief)", F::keys, 5, gKeys, -35, 45, 0, 100, 2, 10, -22, -24, OFF, OFF, false, false },
      "piano low|piano lo|piano lh|piano left hand|piano l hand|piano bass register|piano tief|klavier tief|klavier lh|piano unten|klavier linke hand|piano bass", "", "", 0, 0 },
    { { "rhodes", "Rhodes", F::keys, 5, gKeys, 40, 46, 0, 100, 2, 8, -26, OFF, -22, -30, false, false },
      "rhodes|fender rhodes|suitcase piano|rhodes piano|rhode=", "", "", 0, 0 },
    { { "wurlitzer", "Wurlitzer", F::keys, 5, gKeys, 40, 46, 0, 100, 2, 8, -26, OFF, -22, -30, false, false },
      "wurli|wurlitzer|wurly|wurlie", "", "", 0, 0 },
    { { "epiano", "E-Piano", F::keys, 5, gKeys, 40, 46, 0, 100, 2, 8, -26, OFF, -22, -30, false, false },
      "e piano|epiano|e-piano|electric piano|el piano|elektropiano|elpiano|ep=|eps=|stage piano|stagepiano|digital piano|dx7|dx 7|fm piano|e pno|electric pno|cp70|cp 70|cp80|yamaha cp", "", "", 0, 0 },
    { { "clavinet", "Clavinet", F::keys, 5, gKeys, 30, 46, 0, 100, 2, 6, -28, OFF, -26, OFF, false, false },
      "clavinet|clav=|clavi=|hohner d6|d6=", "", "", 0, 0 },
    { { "organ", "Orgel", F::keys, 5, gKeys, 42, 52, 0, 120, 2, 12, -24, -22, OFF, OFF, false, false },
      "organ|orgel|hammond|b3=|b3 organ|hammond b3|farfisa|vox continental|orgeln|organs=|hammond organ|drawbar|rotary|leslie|harmonium|reed organ", "", "", 0, 0 },
    { { "organ_pipe", "Kirchenorgel", F::keys, 5, gKeys, 0, 85, 12, 140, 2, 40, OFF, -10, OFF, OFF, true, false },
      "pipe organ|kirchenorgel|church organ|pfeifenorgel|orgel pfeifen", "", "", 0, 0 },
    { { "harpsichord", "Cembalo", F::keys, 5, gKeys, 20, 45, 0, 100, 2, 8, -22, -22, OFF, OFF, false, false },
      "harpsichord|cembalo|clavecin|spinet|virginal|clavichord", "", "", 0, 0 },
    { { "celesta", "Celesta", F::keys, 5, gKeys, -38, 70, 2, 100, 2, 6, OFF, -14, OFF, OFF, false, false },
      "celesta|celeste=", "", "", 0, 0 },
    { { "accordion", "Akkordeon", F::keys, 5, gKeys, 30, 48, 0, 110, 2, 8, -22, -24, OFF, OFF, false, false },
      "accordion|akkordeon|accordeon|bandoneon|bandone\xC3\xB3n|squeezebox|schifferklavier|button box|concertina", "", "", 0, 0 },
    { { "melodica", "Melodica", F::keys, 5, gKeys, 30, 46, 0, 100, 3, 4, -22, OFF, -22, OFF, false, false },
      "melodica|melodika|pianica|blasklavier", "", "", 0, 0 },
    { { "keys", "Keys", F::keys, 5, gKeys, 38, 46, 0, 110, 2, 8, -24, -26, OFF, OFF, false, false },
      "keys|keyboard|keyboards|keyz|tasten|tasteninstrument", "", "", 0, 0 },

    // ------------------------------------------------------------------ synths (group Synths)
    { { "synth_pad", "Pad", F::synth, 8, gSynth, 0, 55, 3, 160, 1, 40, OFF, -18, -24, OFF, false, false },
      "pad|pads=|synth pad|padsynth|ambient pad|warm pad|pad synth|choir pad|drone pad|softpad|evolving", "", "", 0, 0 },
    { { "synth_lead", "Synth-Lead", F::synth, 8, gSynth, 25, 40, 0, 100, 3, 8, OFF, OFF, -20, -24, false, false },
      "lead synth|synth lead|synthlead|leadsynth|lead syn|syn lead|mono lead|saw lead|square lead|lead sound|lead pluck", "", "", 0, 0 },
    { { "synth_arp", "Arpeggio", F::synth, 8, gSynth, -35, 52, 2, 120, 2, 10, OFF, -26, OFF, -18, false, false },
      "arp|arps=|arpeggio|arpeggiator|arpeggiated|arpeggios|arp synth|synth arp", "", "", 0, 0 },
    { { "synth_pluck", "Pluck-Synth", F::synth, 8, gSynth, 35, 50, 0, 110, 2, 8, OFF, OFF, -22, OFF, false, false },
      "pluck|plucks=|synth pluck|pluck synth|plucked synth", "string|violin|cello|harp|guitar|bass|pizz", "", 0, 0 },
    { { "synth_keys", "Synthesizer", F::synth, 8, gSynth, 38, 48, 0, 120, 2, 10, OFF, -24, -22, OFF, false, false },
      "synth|synths|synthesizer|synthesiser|syn=|moog|juno|jupiter|prophet|minimoog|obxa|ob xa|sh101|sh 101|polysynth|poly synth|analog synth|analogue synth|wavetable|vsti|keys synth|synth keys|synth chord|synth stab|stabs=|chord synth|synth riff|synth melody", "", "", 0, 0 },
    { { "synth_strings", "Streicher-Synth", F::synth, 8, gSynth, 0, 52, 3, 150, 1, 45, OFF, -16, OFF, OFF, false, false },
      "strings synth|synth strings|string synth|synth string|string machine|stringmachine|solina|string pad|strings pad|pad strings|string ensemble synth", "", "", 0, 0 },
    { { "synth_brass", "Brass-Synth", F::synth, 8, gSynth, 0, 55, 3, 130, 2, 30, OFF, -20, OFF, OFF, false, false },
      "brass synth|synth brass|brass pad|synthbrass|brass stab synth", "", "", 0, 0 },
    { { "synth_seq", "Sequenzer", F::synth, 8, gSynth, -30, 50, 0, 120, 2, 10, OFF, -26, OFF, -22, false, false },
      "seq=|seqs=|sequence|sequencer|sequenz|sequenced|step seq|synth seq|seq synth|bleep|bleeps|blip|bloop", "", "", 0, 0 },
    { { "vocoder", "Vocoder", F::synth, 8, gSynth, 0, 28, 0, 110, 3, 5, -26, OFF, -18, -22, false, false },
      "vocoder|voco=|vocoded|vocod", "", "", 0, 0 },
    { { "theremin", "Theremin", F::synth, 8, gSynth, 20, 45, 0, 100, 3, 4, -22, -20, OFF, OFF, false, false },
      "theremin|ondes martenot|ondes=|musical saw|singing saw|waterphone|glass harmonica|glassharmonica", "", "", 0, 0 },

    // ------------------------------------------------------------------ vocals
    { { "vocal_lead", "Hauptgesang", F::vocal, 1, nullptr, 0, 10, 1, 100, 3, 2, -22, OFF, -14, OFF, false, false },
      "lead vocal|lead vocals|lead vox|lead voc|lv=|main vox|main vocal|main vocals|main voc|hauptgesang|haupt gesang|hauptstimme|lead singer|leads\xC3\xA4nger|leadsaenger|lead s\xC3\xA4nger|leadgesang|lead gesang|solo vocal|solo vocals|solo vox|solo gesang|vocal solo|solostimme|verse lead|chorus lead|bridge lead|lead verse|lead chorus|lead bridge|verse vox|chorus vox|bridge vox|verse vocal|chorus vocal|bridge vocal|vocal verse|vocal chorus|vocal bridge|prechorus lead|ld vox|ld vocal|lead vx|mv=|singer|s\xC3\xA4nger|saenger|s\xC3\xA4ngerin|saengerin|guest vocal|guest vox|gast vocal|gastgesang|feature vocal|feat vocal|featuring=|feat=|duet|duett|~vocal|~vocals|~vox|~voc=|~gesang|~stimme|~vocalist|~voice|~vx=|~lead=|~female=|~male=|~solist|~solisten|~soloist|~soloists", "", "", 0, 0 },
    { { "vocal_double", "Doppelung", F::vocal, 1, nullptr, -18, 13, 1, 100, 3, 2, -26, OFF, -18, OFF, false, false },
      "lead dbl|lead double|main double|vocal double|vox double|double vocal|double vox|vox dbl|vocal dbl|ld dbl|unison|unison vocal|tracked double|dub vox|~double|~doubles=|~dbl=|~doppel|~doppelung|~doubled|~dubs=", "", "", 0, 0 },
    { { "vocal_harmony", "Harmoniegesang", F::vocal, 1, nullptr, -35, 16, 1, 100, 3, 6, -26, -26, -16, OFF, false, false },
      "harmony|harmonies|harmonie|harmonien|harm=|harms=|harmon|harmonie gesang|harmoniegesang|stack vocal|vocal stack|vox stack|high harmony|low harmony|harmony vox|harm vox|harm vocal|hm vox|harmonizer|harmoniser|vocal pad", "", "", 0, 0 },
    { { "vocal_backing", "Backing Vocals", F::vocal, 1, gBacking, -45, 32, 3, 110, 3, 25, -24, -22, -14, OFF, false, false },
      "backing|backings=|background vocal|background vocals|background vox|background voc|bg voc|bgv|bgvs=|bgvox|bg vox|bg vocal|bg vocals|bg=|bvs=|bv=|bvox|bvx|b vox|b vocal|b vocals|bckg|bkg vocal|bkgd|backup vocal|backup vocals|backup singer|back vocal|back vocals|backvox|back vox|begleitgesang|begleitstimme|ooh|oohs=|aah|aahs=|ahh|ooo|gang vocal|gang vocals|crowd vocal|crowd vox|support vocal", "", "", 0, 0 },
    { { "vocal_adlib", "Adlibs", F::vocal, 1, nullptr, 40, 20, 0, 100, 3, 3, -24, OFF, -12, -14, false, false },
      "adlib|adlibs|ad lib|ad libs|ad-lib|ad-libs|ad libitum|fills vocal|vocal fills|vox fills|vocal fill|vox fill|call and response", "", "", 0, 0 },
    { { "vocal_whisper", "Fl\xC3\xBCstern", F::vocal, 1, nullptr, 0, 9, 0, 100, 3, 2, -28, -28, -14, OFF, false, false },
      "whisper|whispers=|fl\xC3\xBCster|fl\xC3\xBCstern|fluester|fl\xC3\xBCsterstimme|asmr|breath|breaths=|breathing|atem=|atmer|vocal breath", "", "", 0, 0 },
    { { "vocal_shout", "Shout / Gang", F::vocal, 1, gBacking, -30, 24, 2, 100, 3, 15, -20, OFF, -16, OFF, false, false },
      "shout|shouts=|yell|yells=|scream|screams=|screamed|growl|growls=|grunt|gang shout|gang shouts|chant|chants=|crowd|crowds=|hey=|heys=|hey hey|hoo=|hoos=|whoa=|whoas=|schrei|schreie", "", "", 0, 0 },
    { { "vocal_rap", "Rap", F::vocal, 1, nullptr, 0, 10, 1, 100, 3, 2, -26, OFF, -18, OFF, false, false },
      "rap=|rapper|rap vocal|rap vox|rap verse|rap lead|mc=|emcee", "", "", 0, 0 },
    { { "vocal_spoken", "Sprechstimme", F::vocal, 1, nullptr, 0, 10, 0, 100, 3, 2, -24, OFF, -22, OFF, false, false },
      "spoken|spoken word|speech|sprecher|sprecherin|narrat|voice over|voiceover|vo=|dialog|dialogue|dialogs=|dialogues=", "", "", 0, 0 },
    { { "vocal_talkbox", "Talkbox", F::vocal, 1, nullptr, 0, 18, 1, 100, 3, 3, OFF, OFF, -18, -22, false, false },
      "talkbox|talk box|talk-box", "", "", 0, 0 },
    { { "vocal_chop", "Vocal Chops", F::vocal, 1, nullptr, -30, 35, 2, 120, 2, 8, OFF, -24, -18, -20, false, false },
      "vocal chop|vox chop|chops=|vocal chops|vocal fx|vox fx|vocal sample|vocal loop|vox chops", "", "", 0, 0 },
    { { "vocal_beatbox", "Beatbox", F::vocal, 1, nullptr, 0, 15, 1, 100, 3, 3, -26, OFF, OFF, OFF, false, false },
      "beatbox|beat box|human beatbox|vocal perc|vox perc|mouth perc|mouth percussion", "", "", 0, 0 },
    { { "vocal_choir", "Chor", F::vocal, 1, gChoir, 0, 62, 6, 140, 2, 70, -26, -12, OFF, OFF, false, false },
      "choir|chor=|ch\xC3\xB6re|choere|choral|chorale|chorgesang|chorstimme|chorstimmen|chors\xC3\xA4nger|chorknaben|kinderchor|children choir|childrens choir|kids choir|gospel choir|gospelchor|vocal ensemble|ensemble vocal|vokalensemble|voices=|stimmen=|mixed choir|gemischter chor|male choir|m\xC3\xA4nnerchor|maennerchor|female choir|frauenchor|womens choir", "", "", 0, 0 },
    { { "choir_soprano", "Sopran", F::vocal, 1, gChoir, -42, 45, 2, 120, 2, 40, -26, -12, OFF, OFF, false, false },
      "soprano|sopran|sopranos=|soprane|sop=|choir soprano|chor sopran|sopran chor", "", "", 10, 2 },
    { { "choir_alto", "Alt", F::vocal, 1, gChoir, -14, 45, 2, 120, 2, 40, -26, -12, OFF, OFF, false, false },
      "alto|altos=|altstimme|alt stimme|altstimmen|alti=|contralto|alto voice|alto vocal|alto choir|choir alto|chor alt|alt chor|~alt=", "", "", 10, 2 },
    { { "choir_tenor", "Tenor", F::vocal, 1, gChoir, 14, 58, 8, 120, 2, 40, -26, -12, OFF, OFF, false, false },
      "tenor|tenors=|tenore|tenorstimme|tenor stimme|ten\xC3\xB6re|tenoere|tenor voice|tenor vocal|tenor choir|choir tenor|chor tenor", "", "", 10, 2 },
    { { "choir_baritone", "Bariton", F::vocal, 1, gChoir, 28, 58, 8, 120, 2, 40, -26, -12, OFF, OFF, false, false },
      "bariton=|baritone=|baritons=|baritone voice|bariton stimme|baritonstimme|baritone vocal|choir baritone", "", "", 10, 2 },
    { { "choir_bass", "Bass (Stimme)", F::vocal, 1, gChoir, 42, 58, 8, 120, 2, 40, -26, -12, OFF, OFF, false, false },
      "bass voice|bassstimme|bass stimme|bass vocal|bass vocals|choir bass|chor bass|bass choir|satb bass|chorbass|choirbass|bass singer", "", "", 10, 2 },

    // ------------------------------------------------------------------ strings (group Streicher)
    { { "violin_1", "Violine 1", F::strings, 6, gStrings, -55, 25, 0, 120, 2, 50, -24, -14, OFF, OFF, false, false },
      "first violin|1st violin|violins 1|violin 1st", "", "", 8, 2 },
    { { "violin_2", "Violine 2", F::strings, 6, gStrings, -30, 28, 0, 120, 2, 50, -24, -14, OFF, OFF, false, false },
      "second violin|2nd violin|violins 2|violin 2nd", "", "", 8, 2 },
    { { "violin_solo", "Violine", F::strings, 6, gStrings, -15, 22, 0, 100, 2, 4, -22, -16, OFF, OFF, false, false },
      "violin|violine|violinen|violins|geige|geigen|fiddle|vln|vl=|vls=|vlns|violon|violino|violini|solo violin|violin solo|solo geige|geige solo|solo violine|violine solo|lead violin|violin lead", "", "", 0, 0 },
    { { "viola", "Bratsche", F::strings, 6, gStrings, 12, 28, 0, 110, 2, 40, -24, -14, OFF, OFF, false, false },
      "viola|violas=|bratsche|bratschen|vla=|vlas=|vla|viole=", "", "", 8, 2 },
    { { "cello", "Cello", F::strings, 6, gStrings, 42, 27, 0, 110, 2, 35, -24, -14, OFF, OFF, false, false },
      "cello|cellos|celli=|cellist|vc=|vlc=|vcl=|violoncello|violoncelli|vcs=", "", "", 8, 2 },
    { { "strings_section", "Streicher", F::strings, 6, gStrings, 0, 32, 0, 150, 2, 60, -22, -14, OFF, OFF, false, false },
      "strings|string section|streicher|streichersatz|streichquartett|string quartet|streichorchester|string orchestra|orchestra strings|string ensemble|streicher ensemble|streichensemble|strings ensemble|streichinstrumente|string bus|strings bus|strg=|strgs=|str=|strs=|pizz|pizzicato|spiccato|staccato strings|legato strings|sul pont|col legno|con sord|sordino|arco=|~quartet|~quartett|~streich|~tremolo", "", "", 0, 0 },
    { { "strings_low", "Tiefe Streicher", F::strings, 6, gStrings, 55, 40, 0, 130, 2, 45, -24, -14, OFF, OFF, true, false },
      "low strings|strings low|lower strings|tiefe streicher|streicher tief|string low|low string|cellos basses|cello bass|celli bassi", "", "", 0, 0 },
    { { "strings_high", "Hohe Streicher", F::strings, 6, gStrings, -40, 30, 0, 130, 2, 45, -24, -14, OFF, OFF, false, false },
      "high strings|strings high|upper strings|hohe streicher|streicher hoch|string high|high string|violins violas", "", "", 0, 0 },
    { { "harp", "Harfe", F::plucked, 6, nullptr, -75, 40, 2, 110, 2, 10, -24, -16, -26, OFF, false, false },
      "harp=|harps=|harpe=|harfe|harfen|arpa=|celtic harp|clarsach|lever harp|concert harp|pedal harp", "", "", 0, 0 },

    // ------------------------------------------------------------------ woodwinds (group Holzbl\xC3\xA4ser)
    { { "flute", "Fl\xC3\xB6te", F::woodwind, 7, gWood, -20, 48, 4, 100, 2, 8, -26, -16, OFF, OFF, false, false },
      "flute|fl\xC3\xB6te|floete|flute section|fl\xC3\xB6ten|floeten|flutes=|flauto|fl=|fls=|querfl\xC3\xB6te|querfloete|alto flute|altfl\xC3\xB6te|altfloete|bass flute|bassfl\xC3\xB6te|bassfloete", "", "", 8, 2 },
    { { "piccolo", "Piccolo", F::woodwind, 7, gWood, -14, 48, 5, 100, 2, 5, -26, -16, OFF, OFF, false, false },
      "piccolo|pikkolo|picc=|pic=|piccolofl\xC3\xB6te|piccolo flute|kleine fl\xC3\xB6te|ottavino", "", "", 6, 2 },
    { { "oboe", "Oboe", F::woodwind, 7, gWood, 5, 48, 4, 100, 2, 6, -26, -16, OFF, OFF, false, false },
      "oboe|oboen|hobo=|ob=|oboes=|hautbois", "", "", 6, 2 },
    { { "english_horn", "Englischhorn", F::woodwind, 7, gWood, 14, 50, 4, 100, 2, 5, -26, -16, OFF, OFF, false, false },
      "english horn|englisch horn|englischhorn|cor anglais|cor ang|eng horn|engl horn|corno inglese", "", "", 0, 0 },
    { { "clarinet", "Klarinette", F::woodwind, 7, gWood, -12, 56, 6, 100, 2, 6, -26, -16, OFF, OFF, false, false },
      "clarinet|klarinette|klarinetten|clarinets=|clarinette|klar=|cl=|cls=|clar=|clari=|clarinetto", "", "", 6, 2 },
    { { "bass_clarinet", "Bassklarinette", F::woodwind, 7, gWood, -4, 56, 6, 100, 2, 6, -26, -16, OFF, OFF, false, false },
      "bass clarinet|bassklarinette|bass klarinette|bassclarinet|bass cl|bass clar|bcl=|bass-klarinette|basset horn|bassett horn|bassetthorn", "", "", 0, 0 },
    { { "bassoon", "Fagott", F::woodwind, 7, gWood, 16, 56, 6, 100, 2, 6, -26, -16, OFF, OFF, false, false },
      "bassoon|fagott|fagotte=|basson=|bsn=|bsns=|fagotto|bassoons=|fagotts=", "", "", 6, 2 },
    { { "contrabassoon", "Kontrafagott", F::woodwind, 7, gWood, 26, 58, 6, 100, 2, 6, -26, -16, OFF, OFF, true, false },
      "contrabassoon|kontrafagott|contra bassoon|contra fagott|kontra fagott|cbsn=|dbl bassoon|double bassoon|kontrafagot|contrafagotto", "", "", 0, 0 },
    { { "sax", "Saxophon", F::woodwind, 7, gWood, 32, 38, 0, 100, 3, 5, -22, -22, -26, OFF, false, false },
      "sax|saxophon|saxophone|saxophones|saxofon|saxofone|saxes=|saxs=|sax section|saxophone section|sax solo|saxsolo|sax lead|sax riff", "", "", 8, 2 },
    { { "sax_soprano", "Sopransaxophon", F::woodwind, 7, gWood, 20, 38, 0, 100, 3, 5, -22, -22, -26, OFF, false, false },
      "soprano sax|sopransax|sopran sax|soprano saxophon|sopran saxophon|soprano saxophone|ssax|s sax|sop sax|soprano saxofon|sopransaxophon|sopransaxofon|soprano sx", "", "", 0, 0 },
    { { "sax_alto", "Altsaxophon", F::woodwind, 7, gWood, 28, 38, 0, 100, 3, 5, -22, -22, -26, OFF, false, false },
      "alto sax|altosax|alt sax|altsax|alto saxophon|alt saxophon|alto saxophone|asax|a sax|alto sx|altosaxophon|altsaxophon|alto saxofon|alt saxofon|eb sax|altosaxofon|altsaxofon", "", "", 0, 0 },
    { { "sax_tenor", "Tenorsaxophon", F::woodwind, 7, gWood, 36, 40, 0, 100, 3, 5, -22, -22, -26, OFF, false, false },
      "tenor sax|tenorsax|tenor saxophon|tenor saxophone|tsax|t sax|tenor sx|tenorsaxophon|tenor saxofon|tenorsaxofon|bb sax", "", "", 0, 0 },
    { { "sax_baritone", "Baritonsaxophon", F::woodwind, 7, gWood, 44, 44, 0, 100, 3, 5, -22, -22, -26, OFF, true, false },
      "baritone sax|bari sax|barisax|baritonesax|bariton sax|baritonsax|bsax|b sax|bari saxophon|baritone saxophone|bariton saxophon|baritonsaxophon|baritonsaxofon|bari sx|baritone saxofon|bass sax|basssax", "", "", 0, 0 },
    { { "recorder", "Blockfl\xC3\xB6te", F::woodwind, 7, gWood, -8, 45, 3, 100, 2, 4, -24, -20, OFF, OFF, false, false },
      "recorder|blockfl\xC3\xB6te|blockfloete|blockflote|soprano recorder|alto recorder|tenor recorder|descant recorder|flauto dolce|blockfl=", "", "", 0, 0 },
    { { "panflute", "Panfl\xC3\xB6te", F::woodwind, 7, gWood, 0, 45, 3, 100, 2, 5, -24, -20, OFF, OFF, false, false },
      "pan flute|panflute|panfl\xC3\xB6te|panfloete|pan pipes|panpipes|pan pipe|syrinx|zampona|siku=", "", "", 0, 0 },
    { { "whistle", "Tin Whistle", F::woodwind, 7, gWood, -10, 45, 3, 100, 2, 4, -24, -20, OFF, OFF, false, false },
      "tin whistle|penny whistle|whistle|irish whistle|low whistle|ocarina|quena|pennywhistle|fife=|pfeife", "", "", 0, 0 },
    { { "ww_section", "Holzbl\xC3\xA4ser", F::woodwind, 7, gWood, 0, 52, 5, 130, 2, 50, -26, -16, OFF, OFF, false, false },
      "woodwinds|woodwind|winds=|wind section|holzbl\xC3\xA4ser|holzblaeser|holzblasinstrumente|holzbl\xC3\xA4sersatz|ww=|wwinds|woods=|holz=|reeds=|reed section|wind ensemble", "", "", 0, 0 },

    // ------------------------------------------------------------------ brass (group Blechbl\xC3\xA4ser)
    { { "trumpet", "Trompete", F::brass, 7, gBrass, 32, 78, 8, 100, 4, 10, -26, -14, -26, OFF, false, false },
      "trumpet|trompete|trompeten|trumpets=|tpt|tpts=|trp=|trps=|trpt|trumpt|tromba|trompette|trumpet section|trumpet solo|bugle|piccolo trumpet|picc trumpet|piccolotrompete|post horn|posthorn", "", "", 8, 2 },
    { { "flugelhorn", "Fl\xC3\xBCgelhorn", F::brass, 7, gBrass, 28, 66, 4, 100, 4, 8, -24, -16, -26, OFF, false, false },
      "flugelhorn|fl\xC3\xBCgelhorn|fluegelhorn|flugel horn|fl\xC3\xBCgel horn|fluegel horn|flugel=", "", "", 8, 2 },
    { { "horn_french", "Waldhorn", F::brass, 7, gBrass, -52, 72, 8, 100, 4, 10, -26, -14, OFF, OFF, false, false },
      "french horn|waldhorn|waldh\xC3\xB6rner|waldhoerner|horn|hn=|hns=|corno|cor=|cors=|fr horn|fr hn|frenchhorn|french horns|althorn|alt horn|alto horn", "", "", 8, 2 },
    { { "trombone", "Posaune", F::brass, 7, gBrass, 52, 80, 8, 100, 4, 10, -26, -14, OFF, OFF, false, false },
      "trombone|posaune|posaunen|trombones=|tbn=|tbns=|tbone|t-bone|trb=|trbs=|trom=|trombon|trombone section|slide trombone|tenor trombone|alto trombone|posaunensatz", "", "", 8, 2 },
    { { "bass_trombone", "Bassposaune", F::brass, 7, gBrass, 58, 82, 8, 100, 4, 10, -26, -14, OFF, OFF, true, false },
      "bass trombone|bassposaune|bass posaune|bass tbn|bass trb|basstrombone|btbn=|btrb=", "", "", 0, 0 },
    { { "tuba", "Tuba", F::brass, 7, gBrass, 72, 84, 8, 100, 4, 12, -26, -14, OFF, OFF, true, false },
      "tuba|tubas=|basstuba|bass tuba|sousaphone|sousaphon|helicon|tba=|sousa=", "", "", 0, 0 },
    { { "euphonium", "Euphonium", F::brass, 7, gBrass, 64, 82, 8, 100, 4, 10, -26, -14, OFF, OFF, false, false },
      "euphonium|euphon=|baritone horn|tenorhorn|tenor horn|baritonhorn|bariton horn|euph=|eupho=", "", "", 0, 0 },
    { { "cornet", "Kornett", F::brass, 7, gBrass, 36, 76, 6, 100, 4, 8, -26, -14, OFF, OFF, false, false },
      "cornet|kornett|kornette|cornets=|cornett", "", "", 8, 2 },
    { { "brass_section", "Bl\xC3\xA4ser", F::brass, 7, gBrass, 30, 80, 8, 110, 4, 50, -26, -14, OFF, OFF, false, false },
      "horns=|horn section|horn sec|h\xC3\xB6rner|hoerner|bl\xC3\xA4ser=|blaeser=|bl\xC3\xA4sersatz|blaesersatz|bl\xC3\xA4sergruppe|brass|brass section|bl\xC3\xA4sersektion|brass sec|brass ensemble|horn line|hornline|brasses=|blechbl\xC3\xA4ser|blechblaeser|blech=|horn stabs|brass stabs|stabs brass|brass hits", "", "", 0, 0 },
    { { "alphorn", "Alphorn", F::world, 7, nullptr, 0, 80, 6, 100, 3, 8, -24, -12, OFF, OFF, true, false },
      "alphorn|alpenhorn|alp horn|shofar", "", "", 0, 0 },

    // ------------------------------------------------------------------ plucked / world
    { { "ukulele", "Ukulele", F::plucked, 2, nullptr, 38, 45, 0, 100, 2, 4, -22, -26, OFF, OFF, false, false },
      "ukulele|uke=|ukes=|ukelele|ukule|cavaquinho|charango|cuatro=", "", "", 0, 0 },
    { { "banjo", "Banjo", F::plucked, 2, nullptr, 40, 48, 0, 100, 2, 4, -22, -26, OFF, OFF, false, false },
      "banjo|banjos=|banjolele|tenor banjo", "", "", 0, 0 },
    { { "mandolin", "Mandoline", F::plucked, 2, nullptr, -35, 46, 0, 100, 2, 4, -22, -26, OFF, OFF, false, false },
      "mandolin|mandoline|mandola|mandolins=|mando=|bandurria|octave mandolin", "", "", 0, 0 },
    { { "bouzouki", "Bouzouki", F::plucked, 2, nullptr, 35, 48, 0, 100, 2, 5, -22, -26, OFF, OFF, false, false },
      "bouzouki|buzuki|bouzoukis|saz=|baglama|cumbus|irish bouzouki|greek bouzouki|tzouras|laouto", "", "", 0, 0 },
    { { "sitar", "Sitar", F::plucked, 2, nullptr, 28, 50, 0, 100, 2, 5, -22, -24, OFF, OFF, false, false },
      "sitar|sitars=|tanpura|tambura|sarod|veena|santoor|santur|surbahar|rubab|rabab", "", "", 0, 0 },
    { { "koto", "Koto", F::plucked, 6, nullptr, -30, 48, 0, 110, 2, 6, -22, -24, OFF, OFF, false, false },
      "koto|shamisen|biwa|guzheng|zheng=|guqin|pipa|yangqin|yang qin|liuqin|gu zheng|ruan=|sanxian", "", "", 0, 0 },
    { { "oud", "Oud", F::plucked, 2, nullptr, 30, 48, 0, 100, 2, 5, -22, -24, OFF, OFF, false, false },
      "oud|ud=|barbat|rebab", "", "", 0, 0 },
    { { "lute", "Laute", F::plucked, 2, nullptr, -28, 46, 0, 100, 2, 5, -22, -22, OFF, OFF, false, false },
      "lute|laute|lauten=|theorbo|theorbe|archlute|vihuela|cittern|citole|gittern|baroque lute|renaissance lute", "", "", 0, 0 },
    { { "zither", "Zither", F::plucked, 6, nullptr, 30, 46, 0, 110, 2, 6, -22, -24, OFF, OFF, false, false },
      "zither|zitter|autoharp|auto harp|psaltery|kantele|kannel|cimbalom|hackbrett", "", "", 0, 0 },
    { { "dulcimer", "Dulcimer", F::plucked, 6, nullptr, -30, 46, 0, 110, 2, 6, -22, -24, OFF, OFF, false, false },
      "dulcimer|hammered dulcimer|appalachian dulcimer|mountain dulcimer|dulcimer=", "", "", 0, 0 },
    { { "balalaika", "Balalaika", F::plucked, 2, nullptr, 32, 48, 0, 100, 2, 5, -22, -24, OFF, OFF, false, false },
      "balalaika|domra|gusli|bandura|kobza", "", "", 0, 0 },
    { { "kalimba", "Kalimba", F::world, 9, nullptr, -20, 50, 0, 100, 2, 4, -22, -22, OFF, OFF, false, false },
      "kalimba|mbira|thumb piano|thumbpiano|sanza|lamellophone|likembe|karimba", "", "", 0, 0 },
    { { "steel_drum", "Steel Drum", F::world, 9, nullptr, 35, 60, 0, 100, 2, 8, -22, -24, OFF, OFF, false, false },
      "steel drum|steeldrum|steel pan|steelpan|pan drum|tenor pan|soca pan|steelband", "", "", 0, 0 },
    { { "bagpipe", "Dudelsack", F::world, 7, nullptr, 25, 70, 6, 100, 3, 6, -24, -14, OFF, OFF, false, false },
      "bagpipe|bagpipes|bag pipe|dudelsack|uilleann|uillean|highland pipes|great highland|gaita|musette|northumbrian|h\xC3\xBCmmelchen", "", "", 0, 0 },
    { { "harmonica", "Mundharmonika", F::world, 7, nullptr, 25, 38, 0, 100, 3, 4, -22, OFF, -22, OFF, false, false },
      "harmonica|mundharmonika|blues harp|bluesharp|mouth organ|chromatic harmonica|blues harmonica|harmonika|harp harmonica", "", "", 0, 0 },
    { { "didgeridoo", "Didgeridoo", F::world, 7, nullptr, 0, 62, 0, 100, 2, 8, -24, -22, OFF, OFF, true, false },
      "didgeridoo|didjeridu|didgeridu|didge=|didj=|yidaki|dijeridoo", "", "", 0, 0 },
    { { "erhu", "Erhu", F::world, 6, nullptr, -20, 45, 0, 100, 2, 4, -22, -22, OFF, OFF, false, false },
      "erhu|er hu|gaohu|jinghu|huqin|morin khuur|morin=", "", "", 0, 0 },
    { { "shakuhachi", "Shakuhachi", F::world, 7, nullptr, -10, 48, 0, 100, 2, 4, -22, -20, OFF, OFF, false, false },
      "shakuhachi|shaku=|suling|xiao=|dizi|di zi|bamboo flute|hulusi|ryuteki|hichiriki|shinobue|bansuri|ney=", "", "", 0, 0 },
    { { "duduk", "Duduk", F::world, 7, nullptr, 15, 55, 0, 100, 2, 5, -22, -20, OFF, OFF, false, false },
      "duduk|doudouk|armenian duduk|zurna|shawm|shehnai|mizmar|rhaita|ghaita|algaita|crumhorn|krummhorn|cornamuse|schalmei|rauschpfeife|pommer|bombarde|piffero|ciaramella|gemshorn", "", "", 0, 0 },

    // ------------------------------------------------------------------ fx / misc (group Effekte)
    { { "fx_riser", "Riser", F::fx, 10, gFx, 0, 50, 10, 150, 1, 30, OFF, -20, OFF, OFF, false, false },
      "riser|risers=|uplifter|uplift|build up|buildup|swell=|swells=|reverse|reverse cymbal|rev cymbal|sweep up|upsweep|rise=|rises=", "", "", 0, 0 },
    { { "fx_downlifter", "Downlifter", F::fx, 10, gFx, 0, 50, 6, 150, 1, 30, OFF, -20, OFF, OFF, false, false },
      "downlifter|downlift|down lifter|downsweep|sweep down|fall=|falls=|faller", "", "", 0, 0 },
    { { "fx_impact", "Impact", F::fx, 10, gFx, 0, 60, 2, 140, 1, 40, OFF, -16, OFF, OFF, false, false },
      "impact|impacts=|boom=|booms=|braam|stinger|stingers=|hit=|hits=|cinematic hit|sub drop|subdrop|thud|slam|slams=|downbeat|punch fx", "", "", 0, 0 },
    { { "fx_sweep", "Sweep / Whoosh", F::fx, 10, gFx, 0, 55, 4, 150, 1, 30, OFF, -20, OFF, OFF, false, false },
      "sweep|sweeps=|whoosh|swoosh|woosh|swish|transition|transitions=|trans=|swipe|flyby|fly by|pass by", "", "", 0, 0 },
    { { "fx_noise", "Noise", F::fx, 10, gFx, 0, 60, 0, 150, 1, 40, OFF, OFF, OFF, OFF, false, false },
      "noise|noises=|white noise|pink noise|vinyl|crackle|static=|hiss|tape noise|tape hiss|vinyl noise|rumble|hum=|buzz=|room tone|roomtone", "", "", 0, 0 },
    { { "fx_drone", "Drone", F::fx, 10, gFx, 0, 65, 2, 170, 1, 70, OFF, -14, OFF, OFF, false, false },
      "drone|drones=|bordun|bourdon|sustain bed|bed=|beds=|dark drone|tonal bed|low drone", "", "", 0, 0 },
    { { "fx_texture", "Textur", F::fx, 10, gFx, 0, 65, 3, 160, 1, 50, OFF, -16, OFF, OFF, false, false },
      "texture|textures|textur|soundscape|sound scape|sound design|sounddesign|granular|glitch|glitches=", "", "", 0, 0 },
    { { "fx_atmo", "Atmo", F::fx, 10, gFx, 0, 75, 4, 180, 1, 80, OFF, -14, OFF, OFF, false, false },
      "atmo|atmos=|atmosphere|atmospheric|atmosph\xC3\xA4" "re|atmosphaere|ambience fx|ambience bed|ambient bed|amb bed|backgrounds=|background fx|bg ambience|ambience track|ambient track", "", "", 0, 0 },
    { { "fx_foley", "Foley / SFX", F::fx, 10, gFx, 0, 50, 0, 100, 2, 10, OFF, -24, OFF, OFF, false, false },
      "foley|foleys=|sfx=|sfx|sound effect|sound effects|soundeffect|effects=|effekte|effekt|spot fx|spot effect|footsteps|footstep|doors=|cloth|props=", "", "", 0, 0 },
    { { "fx", "FX", F::fx, 10, gFx, 0, 55, 2, 120, 1, 30, OFF, -26, OFF, OFF, false, false },
      "~fx|fx=|fxs=|efx=|fx track|fx loop|fx stem|special fx|spfx", "", "", 0, 0 },
    { { "loop", "Loop / Sample", F::other, 10, nullptr, 0, 60, 0, 140, 1, 30, OFF, -30, OFF, OFF, false, false },
      "loop=|loops=|sampler|samples=|sample=|smpl=|sampled|one shot|oneshot|oneshots", "", "", 0, 0 },
    };
    return d;
}

// ---------------------------------------------------------------------------------------- keyword engine
struct Key
{
    juce::StringArray kw;
    juce::String phrase;
    bool whole = false;
    int score = 0;
};
using KeyList = std::vector<Key>;

struct Compiled { KeyList keys, notKeys; };

struct Table
{
    std::vector<Compiled> compiled;
    std::vector<Profile> profiles;
    std::map<std::string, int> byId;
    KeyList nonInstrument;
};

// Parses "a|b|~weak|whole=" into scored keys.
void parseKeys (const char* text, bool ctx, KeyList& out)
{
    for (auto& raw : juce::StringArray::fromTokens (juce::String::fromUTF8 (text), "|", ""))
    {
        auto t = raw.trim();
        if (t.isEmpty())
            continue;
        Key k;
        bool weak = false;
        if (t.startsWithChar ('~')) { weak = true; t = t.substring (1); }
        if (t.endsWithChar ('=')) { k.whole = true; t = t.dropLastCharacters (1); }
        k.kw = Keywords::tokens (t);
        if (k.kw.isEmpty())
            continue;
        k.phrase = " " + k.kw.joinIntoString (" ") + " ";
        int len = 0;
        for (auto& w : k.kw)
            len += w.length();
        k.score = k.kw.size() * 20 + juce::jmin (len, 12) + (k.whole && k.kw.size() == 1 ? 2 : 0) - (weak ? 15 : 0) - (ctx ? 30 : 0);
        out.push_back (std::move (k));
    }
}

// Same rules as Keywords::matches, on pre-tokenised keys (the session arranger evaluates thousands of keys).
bool keyHit (const Keywords::Name& n, const Key& k)
{
    if (k.kw.size() > 1)
        return n.joined.contains (k.phrase);
    const auto& key = k.kw[0];
    for (auto& w : n.words)
    {
        if (k.whole) { if (w == key) return true; continue; }
        if (w == key) return true;
        if (Keywords::excluded (w, key)) continue;
        if (key.length() >= 5 ? w.contains (key) : (w.startsWith (key) || (Keywords::compoundSuffix (key) && w.endsWith (key))))
            return true;
    }
    return false;
}

const Table& table()
{
    static const Table t = []
    {
        Table r;
        for (auto& d : defs())
        {
            Compiled c;
            parseKeys (d.keys, false, c.keys);
            parseKeys (d.ctxKeys, true, c.keys);   // flagged by the score penalty; filtered below
            parseKeys (d.notKeys, false, c.notKeys);
            r.byId[d.p.id] = (int) r.profiles.size();
            r.profiles.push_back (d.p);
            r.compiled.push_back (std::move (c));
        }
        // Not instruments: reverb / delay returns, aux, master, reference, click ...
        parseKeys ("reverb|verb=|delay|echo|return|returns=|retour|aux=|auxiliary|send=|sends=|master|ref=|reference|referenz|click|metronom|clicktrack|cue|talkback|hall=|plate=|chamber=|spring=|slapback|mastering",
                   false, r.nonInstrument);
        return r;
    }();
    return t;
}

const Def& defOf (const Profile* p) { return defs()[(size_t) (p - table().profiles.data())]; }

int detectSide (const Keywords::Name& n, const juce::String& raw)
{
    bool l = false, r = false;
    const bool rnb = raw.containsIgnoreCase ("r&b") || raw.containsIgnoreCase ("rnb");
    for (auto& w : n.words)
    {
        if (w == "l" || w == "left" || w == "links" || w == "lt" || w == "lft" || w == "linke" || w == "linker" || w == "linkes"
            || w == "ohl" || w == "ovl" || w == "ovhl")
            l = true;
        else if ((w == "r" && ! rnb) || w == "right" || w == "rechts" || w == "rt" || w == "rgt" || w == "rechte" || w == "rechter"
                 || w == "rechtes" || w == "ohr" || w == "ovr" || w == "ovhr")
            r = true;
    }
    return l == r ? 0 : (l ? -1 : 1);
}

// First number in the name ("Violin 2", "Tom 3", "Gtr1", "1st Violin", "Violins II"); 12-string, 808, 909 are not numbers.
// a track index at the start: "01 Kick In", "30_Geigen 1", "7. Bass" (not "1st Violins", "2 Violins" is kept as index too)
bool hasLeadingIndex (const juce::String& raw)
{
    const auto t = raw.trimStart();
    int i = 0;
    while (i < t.length() && juce::CharacterFunctions::isDigit (t[i])) ++i;
    if (i == 0 || i > 3 || i >= t.length()) return false;
    const auto c = t[i];
    return c == ' ' || c == '_' || c == '-' || c == '.' || c == ')';
}

int extractNumber (const juce::StringArray& w, bool skipFirst)
{
    for (int i = 0; i < w.size(); ++i)
    {
        const auto& t = w[i];
        const auto next = i + 1 < w.size() ? w[i + 1] : juce::String();
        // a leading number is the track index of the DAW ("01 Kick In", "30 Geigen Ensemble 1")
        if (i == 0 && skipFirst && w.size() > 1 && t.containsOnly ("0123456789")) continue;
        if (t.containsOnly ("0123456789"))
        {
            const int v = t.getIntValue();
            if (v < 1 || v > 32 || t.length() > 2) continue;
            const auto prev = i > 0 ? w[i - 1] : juce::String();
            if (prev == "b" || prev == "d" || prev == "dx" || prev == "cp" || prev == "sp" || prev == "tr" || prev == "mk" || prev == "sh" || prev == "ob" || prev == "lm") continue;   // B3, DX7, CP70 ...
            if (next == "string" || next == "strings" || next == "saiter" || next == "saitige" || next == "zoll" || next == "inch") continue;
            return v;
        }
        if (t == "first" || t == "erste" || t == "ersten" || t == "erster") return 1;
        if (t == "second" || t == "zweite" || t == "zweiten" || t == "zweiter") return 2;
        if (t == "third" || t == "dritte" || t == "dritten" || t == "dritter") return 3;
        if (t == "fourth" || t == "vierte" || t == "vierten" || t == "vierter") return 4;
        if (t == "ii") return 2;
        if (t == "iii") return 3;
        if (t == "iv") return 4;
        if (t == "i" && i == w.size() - 1 && w.size() >= 2) return 1;
    }
    return 0;
}

// Session knowledge that resolves ambiguous names.
struct Ctx { bool drums = false, orch = false, choir = false; };

Match recogniseCtx (const juce::String& trackName, const Ctx& c)
{
    Match res;
    const Keywords::Name n (trackName);
    if (n.words.isEmpty())
        return res;
    const auto& t = table();

    // second view without pure numbers, so that "Gtr 2 DI" still matches the phrase "gtr di"
    juce::StringArray noNum;
    for (auto& w : n.words)
        if (! w.containsOnly ("0123456789"))
            noNum.add (w);
    const Keywords::Name n2 (noNum.joinIntoString (" "));
    auto hit = [&] (const Key& k) { return keyHit (n, k) || keyHit (n2, k); };

    for (auto& k : t.nonInstrument)
        if (hit (k))
            return res;

    int best = -1000, bi = -1;
    for (size_t i = 0; i < t.compiled.size(); ++i)
    {
        const auto& cd = t.compiled[i];
        bool blocked = false;
        for (auto& k : cd.notKeys)
            if (hit (k)) { blocked = true; break; }
        if (blocked)
            continue;
        for (auto& k : cd.keys)
        {
            if (k.score <= best) continue;
            // context keys carry the -30 penalty: only usable when the session has drums
            if (k.score < 0 && ! c.drums) continue;
            if (hit (k)) { best = k.score; bi = (int) i; }
        }
    }
    if (bi < 0)
        return res;

    res.side = detectSide (n, trackName);
    res.number = extractNumber (n.words, hasLeadingIndex (trackName));

    std::string id = t.profiles[(size_t) bi].id;
    auto is = [&] (const char* x) { return id == x; };
    auto setId = [&] (const char* x) { id = x; bi = t.byId.at (x); };

    if (is ("tom_rack") && res.number == 0)
    {
        if (Keywords::any (n, { "high tom", "hi tom", "tom high", "tom hi", "hightom", "hitom", "small tom", "tom small", "hohe tom", "hoher tom", "hochtom" })) res.number = 1;
        else if (Keywords::any (n, { "mid tom", "tom mid", "midtom" })) res.number = 2;
    }
    if (is ("violin_solo") && ! Keywords::matches (n, "solo"))
    {
        // a section (plural or "Ensemble") is never a solo violin: 1st violins unless it says 2
        const bool section = Keywords::any (n, { "geigen=", "violinen=", "violins=", "violini=", "vlns=", "ensemble", "ens=", "section", "sektion", "satz=", "tutti" });
        if (res.number == 2) setId ("violin_2");
        else if (res.number == 1 || section || (c.orch && res.number == 0)) setId ("violin_1");
    }
    if (c.orch)
    {
        if (is ("brass_section") && Keywords::any (n, { "horns=", "h\xC3\xB6rner", "hoerner", "horn section", "horn sec", "horn line", "hornline" })) setId ("horn_french");
        else if (is ("bass_upright")) setId ("double_bass");
        else if (is ("kick")) setId ("orch_bass_drum");
        else if (is ("snare") || is ("snare_top")) setId ("orch_snare");
        else if (is ("crash") || is ("cymbal")) setId ("orch_cymbals");
    }
    else
    {
        if (is ("horn_french") && ! Keywords::any (n, { "french", "wald", "corno", "cor=", "cors=", "hn=", "hns=", "althorn", "alt horn", "alto horn", "frenchhorn" }))
            setId ("brass_section");
    }
    if (c.choir && is ("bass_electric")
        && ! Keywords::any (n, { "gitarre", "guitar", "gtr", "di=", "amp", "e bass", "ebass", "elektro", "electric", "synth", "sub", "808", "upright", "fretless", "slap" }))
        setId ("choir_bass");
    if (c.drums && is ("loop") && Keywords::any (n, { "sample=", "samples=", "smpl=", "sampler" }) && ! Keywords::any (n, { "loop=", "loops=" }))
        setId ("drum_sample");

    res.profile = &t.profiles[(size_t) bi];
    res.confidence = juce::jlimit (0.3f, 1.0f, 0.45f + (float) (juce::jmax (best, 0) - 5) / 60.0f);
    return res;
}

// Which kind of session is this? (counted over a context free first pass)
Ctx detectContext (const std::vector<Match>& m)
{
    int drums = 0, strings = 0, ww = 0, brass = 0, op = 0, gtr = 0, strict = 0, choirParts = 0;
    for (auto& x : m)
    {
        if (x.profile == nullptr) continue;
        const std::string id = x.profile->id;
        switch (x.profile->family)
        {
            case F::drums: ++drums; ++strict; break;
            case F::guitar: ++gtr; ++strict; break;
            case F::synth: ++strict; break;
            case F::bass: if (id == "bass_upright") ++strings; else if (id != "bass_electric") ++strict; break;
            case F::strings: ++strings; break;
            case F::woodwind: if (id.rfind ("sax", 0) == 0) ++strict; else ++ww; break;
            case F::brass: ++brass; break;
            case F::orchestralPerc: ++op; break;
            case F::vocal:
                if (id == "choir_soprano" || id == "choir_alto" || id == "choir_tenor" || id == "choir_baritone" || id == "choir_bass") ++choirParts;
                break;
            case F::percussion: case F::keys: case F::plucked: case F::world: case F::fx: case F::other: break;
        }
    }
    Ctx c;
    c.drums = drums > 0;
    const int orchScore = strings + ww + brass + op;
    c.orch = orchScore >= 3 && orchScore > 2 * strict;
    c.choir = choirParts >= 2 && drums == 0 && gtr == 0;
    return c;
}

std::string unitKey (const std::string& id)
{
    if (id == "gtr_di" || id == "gtr_amp") return "gtr_electric";
    if (id == "bass_di" || id == "bass_amp") return "bass_electric";
    return id;
}

bool startsWith (const std::string& s, const char* p) { return s.rfind (p, 0) == 0; }

// toms / cymbals are laid out by the kit logic (not by the generic pair spreading)
bool kitSpecial (const std::string& id)
{
    return (startsWith (id, "tom") && id != "tom_bus") || id == "ride" || id == "crash" || id == "china" || id == "splash" || id == "stack" || id == "cymbal";
}

bool spreadable (const Def& d)
{
    const std::string id = d.p.id;
    if (kitSpecial (id)) return false;
    if (d.p.family != F::drums) return true;
    return id == "overhead" || id == "overhead_stereo" || id == "room" || id == "room_far" || id == "room_mono" || id == "drum_bus" || id == "tom_bus" || id == "drum_machine";
}

Placement fromProfile (const Profile& pr)
{
    Placement p;
    p.pan = pr.pan; p.distance = pr.distance; p.height = pr.height; p.width = pr.width; p.direction = 0.0f;
    p.size = pr.size; p.radiation = pr.radiation; p.icon = pr.icon;
    p.sendRoom = pr.sendRoom; p.sendHall = pr.sendHall; p.sendPlate = pr.sendPlate; p.sendEffect = pr.sendEffect;
    p.monoBass = pr.monoBass; p.known = true;
    {
        // only the pieces placed by the kit geometry mirror with the perspective; mics named
        // L / R (overheads, rooms) are real channel sides and stay where they are
        const std::string id = pr.id;
        p.drumKit = pr.family == F::drums && (kitSpecial (id) || startsWith (id, "hihat") || startsWith (id, "hat"));
    }
    p.group = pr.group != nullptr ? juce::String::fromUTF8 (pr.group) : juce::String();
    return p;
}

// Orchestral instruments inside a band: closer, less wide (pop string section / horn section behind the rhythm group).
void bandTransform (Placement& p, const Profile& pr)
{
    const bool orchFamily = pr.family == F::strings || pr.family == F::woodwind || pr.family == F::brass || pr.family == F::orchestralPerc;
    if (orchFamily && std::strncmp (pr.id, "sax", 3) != 0)
    {
        p.pan *= 0.8f;
        p.distance = 0.5f * p.distance + 22.0f;
    }
    else if (std::strcmp (pr.id, "harp") == 0)
    {
        p.pan = -50.0f;
        p.distance = 55.0f;
    }
}

struct Unit
{
    std::string key;
    int def = -1, number = 0, side = 0;
    std::vector<int> tracks;
};

bool lateralInstrument (Family f)
{
    return f == F::guitar || f == F::keys || f == F::synth || f == F::plucked || f == F::world || f == F::percussion;
}
} // namespace

// ---------------------------------------------------------------------------------------------- public API
const std::vector<Profile>& allProfiles() { return table().profiles; }

Match recognise (const juce::String& trackName) { return recogniseCtx (trackName, Ctx()); }

std::vector<Placement> arrange (const juce::StringArray& names)
{
    const int n = names.size();
    std::vector<Match> m ((size_t) n);
    Ctx c;
    for (int i = 0; i < n; ++i) m[(size_t) i] = recogniseCtx (names[i], c);
    c = detectContext (m);
    for (int i = 0; i < n; ++i) m[(size_t) i] = recogniseCtx (names[i], c);

    std::vector<Placement> out ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        if (m[(size_t) i].profile == nullptr) continue;
        const auto& pr = *m[(size_t) i].profile;
        auto& p = out[(size_t) i];
        p = fromProfile (pr);
        const std::string id = pr.id;
        if (! c.orch)
            bandTransform (p, pr);
        if (c.orch && (id == "vocal_choir" || startsWith (id, "choir_")))
        {
            // choir behind the orchestra on risers
            const int row = (id == "choir_tenor" || id == "choir_baritone" || id == "choir_bass") ? 1 : 0;
            p.distance = 90.0f + 6.0f * (float) row;
            p.height = 14.0f + 5.0f * (float) row;
            p.width = 120.0f;
        }
    }

    // ---- units: same instrument + same number + same side = one source (DI + amp + mic share a position)
    std::vector<Unit> units;
    std::vector<std::string> groupOrder;
    std::map<std::string, std::vector<int>> groups;
    for (int i = 0; i < n; ++i)
    {
        const auto& mt = m[(size_t) i];
        if (mt.profile == nullptr) continue;
        const Def& d = defOf (mt.profile);
        if (! spreadable (d)) continue;
        const std::string key = unitKey (mt.profile->id);
        auto& g = groups[key];
        if (g.empty()) groupOrder.push_back (key);
        int found = -1;
        for (int u : g)
            if (units[(size_t) u].number == mt.number && units[(size_t) u].side == mt.side) { found = u; break; }
        if (found < 0)
        {
            Unit u;
            u.key = key; u.def = (int) (mt.profile - table().profiles.data()); u.number = mt.number; u.side = mt.side;
            units.push_back (u);
            found = (int) units.size() - 1;
            g.push_back (found);
        }
        units[(size_t) found].tracks.push_back (i);
    }

    std::vector<float> unitPan (units.size(), 0.0f);
    std::map<std::string, int> groupCount;
    for (auto& key : groupOrder)
    {
        auto& g = groups[key];
        const int cnt = (int) g.size();
        groupCount[key] = cnt;
        const Def& d = defs()[(size_t) units[(size_t) g[0]].def];
        const float base = out[(size_t) units[(size_t) g[0]].tracks[0]].pan;
        bool anySide = false;
        for (int u : g) anySide = anySide || units[(size_t) u].side != 0;

        std::vector<int> ord = g;
        std::stable_sort (ord.begin(), ord.end(), [&] (int a, int b)
        {
            const auto& A = units[(size_t) a]; const auto& B = units[(size_t) b];
            return A.side != B.side ? A.side < B.side : A.number < B.number;
        });

        bool narrow = false;
        std::vector<float> pos ((size_t) cnt, base);     // by order index
        std::vector<bool> mirror ((size_t) cnt, false);
        float distAdd = 0.0f;
        if (d.mode == 2)
        {
            const float half = d.pair > 0.0f ? d.pair : 10.0f;
            if (cnt >= 2)
            {
                const float w = juce::jmin (half * (1.0f + 0.15f * (float) (cnt - 2)), 25.0f);
                for (int k = 0; k < cnt; ++k) pos[(size_t) k] = base - w + 2.0f * w * (float) k / (float) (cnt - 1);
            }
        }
        else
        {
            float half = d.pair > 0.0f ? d.pair : std::fabs (base);
            const bool centred = std::fabs (base) < 8.0f && d.pair <= 0.0f;
            bool spread = true;
            if (centred)
            {
                if (cnt >= 2 && anySide) { half = 50.0f; narrow = true; }
                else spread = false;
            }
            if (spread)
            {
                if (cnt == 1)
                {
                    const int sd = units[(size_t) ord[0]].side;
                    pos[0] = sd != 0 ? (float) sd * half : (d.mode == 1 ? 0.0f : base);
                }
                else
                {
                    const float w = cnt == 2 ? half : juce::jmin (90.0f, half * (1.0f + 0.15f * (float) (cnt - 2)));
                    for (int k = 0; k < cnt; ++k)
                    {
                        pos[(size_t) k] = -w + 2.0f * w * (float) k / (float) (cnt - 1);
                        mirror[(size_t) k] = 2 * k > cnt - 1;
                    }
                }
            }
        }
        if (cnt >= 3) distAdd = juce::jmin (8.0f, 2.0f * (float) (cnt - 2));
        for (int k = 0; k < cnt; ++k)
        {
            const int u = ord[(size_t) k];
            unitPan[(size_t) u] = pos[(size_t) k];
            for (int t : units[(size_t) u].tracks)
            {
                auto& p = out[(size_t) t];
                p.pan = pos[(size_t) k];
                p.distance += distAdd;
                p.mirrorInGroup = mirror[(size_t) k];
                if (narrow) p.width = 100.0f;
            }
        }
    }

    // ---- band balance: lone off-centre sources alternate sides (separate running sums for vocals / instruments)
    if (! c.orch && ! c.choir)
    {
        float sumInstr = 0.0f, sumVox = 0.0f;
        for (size_t ui = 0; ui < units.size(); ++ui)
        {
            const Def& d = defs()[(size_t) units[ui].def];
            const bool vox = d.p.family == F::vocal;
            if (! vox && ! lateralInstrument (d.p.family)) continue;
            float& sum = vox ? sumVox : sumInstr;
            float pan = unitPan[ui];
            if (groupCount[units[ui].key] == 1 && units[ui].side == 0 && d.mode == 0 && std::fabs (pan) >= 15.0f && std::fabs (sum) >= 10.0f)
            {
                pan = (sum > 0.0f ? -1.0f : 1.0f) * std::fabs (pan);
                for (int t : units[ui].tracks) out[(size_t) t].pan = pan;
            }
            sum += pan;
        }
    }

    // ---- drum kit: toms from the rack (audience right) to the floor tom (audience left), cymbals by side / number
    {
        struct TomUnit { bool floor; int number; std::vector<int> tracks; };
        std::vector<TomUnit> toms;
        static const float crashPan[6] = { 30.0f, -12.0f, 46.0f, -24.0f, 54.0f, -36.0f };
        for (int i = 0; i < n; ++i)
        {
            const auto& mt = m[(size_t) i];
            if (mt.profile == nullptr) continue;
            const std::string id = mt.profile->id;
            auto& p = out[(size_t) i];
            if (id == "tom" || id == "tom_rack" || id == "tom_floor")
            {
                const bool fl = id == "tom_floor";
                int found = -1;
                for (size_t k = 0; k < toms.size(); ++k)
                    if (toms[k].floor == fl && mt.number != 0 && toms[k].number == mt.number) { found = (int) k; break; }
                if (found < 0) { toms.push_back ({ fl, mt.number, {} }); found = (int) toms.size() - 1; }
                toms[(size_t) found].tracks.push_back (i);
            }
            else if (id == "ride" || id == "crash" || id == "china" || id == "splash" || id == "stack" || id == "cymbal")
            {
                const float prof = mt.profile->pan;
                if (mt.side != 0) p.pan = (float) mt.side * juce::jmax (std::fabs (prof), 30.0f);
                else if (id == "crash") p.pan = crashPan[(juce::jmax (mt.number, 1) - 1) % 6];
                else if (id == "ride" && mt.number >= 2) p.pan = -48.0f;
            }
        }
        std::stable_sort (toms.begin(), toms.end(), [] (const TomUnit& a, const TomUnit& b)
        {
            if (a.floor != b.floor) return ! a.floor;
            return (a.number == 0 ? 100 : a.number) < (b.number == 0 ? 100 : b.number);
        });
        const int tn = (int) toms.size();
        for (int k = 0; k < tn; ++k)
        {
            const float pan = tn == 1 ? (toms[(size_t) k].floor ? -16.0f : 6.0f) : 12.0f - 30.0f * (float) k / (float) (tn - 1);
            const float h = tn == 1 ? (toms[(size_t) k].floor ? -5.0f : 2.0f) : 2.0f - 7.0f * (float) k / (float) (tn - 1);
            for (int t : toms[(size_t) k].tracks) { out[(size_t) t].pan = pan; out[(size_t) t].height = h; }
        }
    }

    for (auto& p : out)
    {
        p.pan = juce::jlimit (-100.0f, 100.0f, p.pan);
        p.distance = juce::jlimit (0.0f, 100.0f, p.distance);
        p.height = juce::jlimit (-45.0f, 45.0f, p.height);
        p.width = juce::jlimit (0.0f, 200.0f, p.width);
        p.size = juce::jlimit (0.0f, 100.0f, p.size);
    }
    return out;
}
} // namespace InstrumentDb
