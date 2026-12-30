#include "Spurdaten.h"

namespace Spurdaten
{
static constexpr int marke = 0x53505244;         // "SPRD"
juce::File ordner() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Spatzelino/Spurdaten"); }
static juce::File datei (const juce::String& id) { return ordner().getChildFile (juce::File::createLegalFileName (id) + ".spur"); }

bool schreibe (const Daten& d)
{
    if (d.instanzId.isEmpty() || ! ordner().createDirectory()) return false;
    juce::MemoryOutputStream o;
    o.writeInt (marke); o.writeInt (fassung);
    for (auto* s : { &d.instanzId, &d.kanalUid, &d.spurname, &d.instrument, &d.genre }) o.writeString (*s);
    for (float f : { d.ziel, d.erlaubt, d.gain, d.rauschen, d.laut, d.tiefsterTon }) o.writeFloat (f);
    o.writeInt ((int) d.pegel.size()); for (auto p : d.pegel) o.writeShort (p);
    for (auto* l : { &d.pausen, &d.atmer, &d.sLaute }) { o.writeInt ((int) l->size()); for (auto& b : *l) { o.writeFloat (b.von); o.writeFloat (b.bis); } }
    o.writeInt ((int) d.einsaetze.size()); for (float f : d.einsaetze) o.writeFloat (f);
    o.writeInt ((int) d.teile.size()); for (auto& t : d.teile) { o.writeFloat (t.ab); o.writeInt (t.art); }
    juce::TemporaryFile t (datei (d.instanzId));                  // a reader never sees half a file
    return t.getFile().replaceWithData (o.getData(), o.getDataSize()) && t.overwriteTargetFileWithTemporary();
}
void loesche (const juce::String& id) { if (id.isNotEmpty()) datei (id).deleteFile(); }

bool lies (const juce::File& f, Daten& d)
{
    juce::MemoryBlock m; if (! f.loadFileAsData (m)) return false;
    juce::MemoryInputStream i (m, false);
    if (i.readInt() != marke || i.readInt() < 1) return false;
    for (auto* s : { &d.instanzId, &d.kanalUid, &d.spurname, &d.instrument, &d.genre }) *s = i.readString();
    for (auto* x : { &d.ziel, &d.erlaubt, &d.gain, &d.rauschen, &d.laut, &d.tiefsterTon }) *x = i.readFloat();
    const auto zahl = [&i] (int gross) { const int n = i.readInt(); return n >= 0 && (juce::int64) n * gross <= i.getNumBytesRemaining() ? n : -1; };
    int n = zahl (2); if (n < 0) return false; d.pegel.resize ((size_t) n); for (auto& p : d.pegel) p = i.readShort();
    for (auto* l : { &d.pausen, &d.atmer, &d.sLaute }) { n = zahl (8); if (n < 0) return false; l->resize ((size_t) n); for (auto& b : *l) { b.von = i.readFloat(); b.bis = i.readFloat(); } }
    n = zahl (4); if (n < 0) return false; d.einsaetze.resize ((size_t) n); for (auto& x : d.einsaetze) x = i.readFloat();
    n = zahl (8); if (n < 0) return false; d.teile.resize ((size_t) n); for (auto& t : d.teile) { t.ab = i.readFloat(); t.art = i.readInt(); }
    return true;
}
std::vector<Daten> alle()
{
    std::vector<Daten> v;
    for (auto& f : ordner().findChildFiles (juce::File::findFiles, false, "*.spur"))
    {
        if (juce::Time::getCurrentTime() - f.getLastModificationTime() > juce::RelativeTime::days (7)) { f.deleteFile(); continue; }
        Daten d; if (lies (f, d)) v.push_back (std::move (d));
    }
    return v;
}
static juce::File regelDatei (const juce::String& id) { return ordner().getChildFile (juce::File::createLegalFileName (id) + ".regel"); }
juce::Time zuletztGeschrieben (const juce::String& id) { return datei (id).getLastModificationTime(); }
bool schreibeRegelung (const Regelung& r)
{
    if (r.instanzId.isEmpty() || r.kanalUid.isEmpty() || ! ordner().createDirectory()) return false;
    juce::MemoryOutputStream o; o.writeInt (marke + 1); o.writeInt (fassung); o.writeString (r.instanzId); o.writeString (r.kanalUid); o.writeFloat (r.schnitt); o.writeFloat (r.von); o.writeFloat (r.bis); o.writeInt (r.module); o.writeInt ((int) r.gr.size()); for (auto v : r.gr) o.writeShort (v);
    juce::TemporaryFile t (regelDatei (r.instanzId)); return t.getFile().replaceWithData (o.getData(), o.getDataSize()) && t.overwriteTargetFileWithTemporary();
}
void loescheRegelung (const juce::String& id) { if (id.isNotEmpty()) regelDatei (id).deleteFile(); }
bool liesRegelung (const juce::String& uid, Regelung& r, juce::Time neuer)
{
    if (uid.isEmpty()) return false; bool da = false; juce::Time beste = neuer;
    for (auto& f : ordner().findChildFiles (juce::File::findFiles, false, "*.regel"))
    {
        const auto zeit = f.getLastModificationTime(); if (juce::Time::getCurrentTime() - zeit > juce::RelativeTime::days (7)) { f.deleteFile(); continue; } if (zeit <= beste) continue;
        juce::MemoryBlock m; if (! f.loadFileAsData (m)) continue; juce::MemoryInputStream i (m, false); if (i.readInt() != marke + 1 || i.readInt() < 1) continue; Regelung q; q.instanzId = i.readString(); q.kanalUid = i.readString(); if (q.kanalUid != uid) continue;
        q.schnitt = i.readFloat(); q.von = i.readFloat(); q.bis = i.readFloat(); q.module = i.readInt(); const int n = i.readInt(); if (n < 0 || (juce::int64) n * 2 > i.getNumBytesRemaining()) continue; q.gr.resize ((size_t) n); for (auto& v : q.gr) v = i.readShort(); r = std::move (q); beste = zeit; da = true;
    }
    return da;
}
}
