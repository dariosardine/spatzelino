#include "HostDaten.h"
#define JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY 1
#include <juce_audio_processors_headless/format_types/juce_VST3Headers.h>
#undef JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY

using namespace Steinberg;

namespace
{
    // UTF-16 to UTF-8 without memory allocation (runs on the audio thread)
    template <size_t N> void alsUtf8 (const Vst::TChar* q, int laenge, char (&ziel)[N]) noexcept
    {
        int n = 0;
        for (int i = 0; q != nullptr && i < laenge && q[i] != 0; ++i)
        {
            std::uint32_t c = (std::uint16_t) q[i];
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < laenge)
                c = 0x10000 + ((c - 0xd800) << 10) + ((std::uint32_t) (std::uint16_t) q[++i] - 0xdc00);
            const int b = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            if (n + b >= (int) N) break;
            if (b == 1) ziel[n++] = (char) c;
            else
            {
                static constexpr std::uint8_t kopf[] = { 0, 0, 0xc0, 0xe0, 0xf0 };
                for (int j = b - 1; j > 0; --j) { ziel[n + j] = (char) (0x80 | (c & 0x3f)); c >>= 6; }
                ziel[n] = (char) (kopf[b] | c);
                n += b;
            }
        }
        ziel[n] = 0;
    }
    juce::String text (const Vst::TChar* t) { return juce::String (juce::CharPointer_UTF16 (reinterpret_cast<const juce::CharPointer_UTF16::CharType*> (t))); }
}

void HostDaten::setIComponentHandler (FUnknown* h)
{
    if (auto* s = p()) s->handlerZeiger.store ((std::uint64_t) (juce::pointer_sized_uint) h);
}

void HostDaten::setIHostApplication (FUnknown* h)
{
    auto* s = p();
    if (s == nullptr) return;
    s->hostZeiger.store ((std::uint64_t) (juce::pointer_sized_uint) h);
    void* o = nullptr;
    if (h != nullptr && h->queryInterface (Vst::IHostApplication_iid, &o) == kResultOk && o != nullptr)
    {
        auto* a = static_cast<Vst::IHostApplication*> (o);
        Vst::String128 n {};
        if (a->getName (n) == kResultOk) s->hostName.schreibe (text (n).toRawUTF8());
        a->release();
    }
}

void HostDaten::spatzelinoChannelContext (void* liste)
{
    auto* s = p();
    auto* l = static_cast<Vst::IAttributeList*> (liste);
    if (s == nullptr || l == nullptr) return;
    namespace CC = Vst::ChannelContext;
    using namespace Verzeichnis;
    int felder = s->kanalFelder.load();
    auto zeichen = [&] (Vst::IAttributeList::AttrID id, int feld, auto& ziel)
    {
        Vst::TChar t[256] {};
        if (l->getString (id, t, sizeof (t) - sizeof (Vst::TChar)) == kResultTrue) { ziel.schreibe (text (t).toRawUTF8()); felder |= feld; return true; }
        return false;
    };
    auto zahl = [&] (Vst::IAttributeList::AttrID id, int feld, auto& ziel)
    {
        int64 v = 0;
        if (l->getInt (id, v) == kResultTrue) { ziel.store ((typename std::decay_t<decltype (ziel)>::value_type) v); felder |= feld; }
    };
    zeichen (CC::kChannelNameKey, feldName, s->kanalName);
    if (zeichen (CC::kChannelUIDKey, feldUid, s->kanalUid)) s->kanalHash.store (hash (s->kanalUid.lies()));
    zeichen (CC::kChannelIndexNamespaceKey, feldBereich, s->kanalBereich);
    zahl (CC::kChannelRuntimeIDKey, feldLaufzeit, s->laufzeitId);
    zahl (CC::kChannelIndexKey, feldIndex, s->kanalIndex);
    zahl (CC::kChannelIndexNamespaceOrderKey, feldBereichIndex, s->bereichIndex);
    zahl (CC::kChannelColorKey, feldFarbe, s->farbe);
    zahl (CC::kChannelPluginLocationKey, feldOrt, s->ort);
    s->kanalFelder.store (felder);
    s->kanalMeldungen.fetch_add (1);
}

void HostDaten::spatzelinoProcessData (void* daten, int modus)
{
    auto* s = p();
    auto* d = static_cast<Vst::ProcessData*> (daten);
    if (s == nullptr || d == nullptr) return;

    s->bloecke.fetch_add (1);
    (modus == Vst::kOffline ? s->bloeckeOffline : modus == Vst::kPrefetch ? s->bloeckeVorab : s->bloeckeLive).fetch_add (1);

    if (auto* c = d->processContext)
    {
        using PC = Vst::ProcessContext;
        const bool laeuft = (c->state & PC::kPlaying) != 0;
        s->kontextFelder.store ((std::int32_t) c->state);
        s->laeuft.store (laeuft ? 1 : 0);
        s->nimmtAuf.store ((c->state & PC::kRecording) != 0 ? 1 : 0);
        if ((c->state & PC::kTempoValid) != 0) s->tempo.store (c->tempo);
        if ((c->state & PC::kProjectTimeMusicValid) != 0) s->ppq.store (c->projectTimeMusic);
        if ((c->state & PC::kTimeSigValid) != 0) { s->taktZaehler.store (c->timeSigNumerator); s->taktNenner.store (c->timeSigDenominator); }
        if ((c->state & PC::kChordValid) != 0)
        {
            s->akkordFeldBloecke.fetch_add (1);
            s->akkordGrundton.store (c->chord.keyNote);
            s->akkordBass.store (c->chord.rootNote);
            s->akkordMaske.store ((std::uint16_t) c->chord.chordMask);
        }
        if (d->numSamples > 0)
            Verzeichnis::meldeBlock (platz.load(), c->projectTimeSamples, laeuft);
    }

    if (auto* e = d->inputEvents)
    {
        const auto n = e->getEventCount();
        for (int32 i = 0; i < n; ++i)
        {
            Vst::Event ev {};
            if (e->getEvent (i, ev) != kResultOk) continue;
            char t[48];
            if (ev.type == Vst::Event::kChordEvent)
            {
                s->akkordEreignisse.fetch_add (1);
                s->akkordGrundton.store (ev.chord.root); s->akkordBass.store (ev.chord.bassNote); s->akkordMaske.store ((std::uint16_t) ev.chord.mask);
                alsUtf8 (ev.chord.text, ev.chord.textLen, t); s->akkordText.schreibe (t);
            }
            else if (ev.type == Vst::Event::kScaleEvent)
            {
                s->skalenEreignisse.fetch_add (1);
                alsUtf8 (ev.scale.text, ev.scale.textLen, t); s->skalenText.schreibe (t);
            }
            else if (ev.type == Vst::Event::kNoteOnEvent)
                s->notenEreignisse.fetch_add (1);
        }
    }
}
