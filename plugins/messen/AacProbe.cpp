// Encodes a file as AAC with the encoder that is part of Windows and hands back the decoded sound, so the
// peaks after encoding can be measured. YouTube and Apple Music play AAC. On other systems nothing happens.
#include <functional>
#include <string>
#include <vector>
#include "AacProbe.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <algorithm>
namespace
{
template <class T> struct Zeiger { T* p = nullptr; ~Zeiger() { if (p != nullptr) p->Release(); } T** operator&() { return &p; } T* operator->() const { return p; } explicit operator bool() const { return p != nullptr; } };
// loaded at run time: Windows without media features must still be able to load the plugin
struct Media
{
    HMODULE plat = LoadLibraryW (L"mfplat.dll"), rw = LoadLibraryW (L"mfreadwrite.dll"); bool ok = false;
    decltype (&MFStartup) start = nullptr; decltype (&MFShutdown) stopp = nullptr; decltype (&MFCreateMediaType) typ = nullptr; decltype (&MFCreateMemoryBuffer) puffer = nullptr; decltype (&MFCreateSample) probe = nullptr; decltype (&MFCreateSinkWriterFromURL) schreiber = nullptr; decltype (&MFCreateSourceReaderFromURL) leser = nullptr;
    template <class F> static void hol (HMODULE m, const char* n, F& f) { f = m != nullptr ? reinterpret_cast<F> (reinterpret_cast<void*> (GetProcAddress (m, n))) : nullptr; }
    Media() { hol (plat, "MFStartup", start); hol (plat, "MFShutdown", stopp); hol (plat, "MFCreateMediaType", typ); hol (plat, "MFCreateMemoryBuffer", puffer); hol (plat, "MFCreateSample", probe); hol (rw, "MFCreateSinkWriterFromURL", schreiber); hol (rw, "MFCreateSourceReaderFromURL", leser); ok = start != nullptr && stopp != nullptr && typ != nullptr && puffer != nullptr && probe != nullptr && schreiber != nullptr && leser != nullptr && SUCCEEDED (start (MF_VERSION, MFSTARTUP_LITE)); }
    ~Media() { if (ok) stopp(); if (rw != nullptr) FreeLibrary (rw); if (plat != nullptr) FreeLibrary (plat); }
};
struct Com { HRESULT r = CoInitializeEx (nullptr, COINIT_MULTITHREADED); ~Com() { if (SUCCEEDED (r)) CoUninitialize(); } };
}
bool aacProbe (const std::wstring& datei, int rate, int kbit, const std::function<int (float*, int)>& quelle, const std::function<bool (const float*, int)>& ziel)
{
    Com com; Media m; if (! m.ok) return false;
    {
        Zeiger<IMFSinkWriter> w; if (FAILED (m.schreiber (datei.c_str(), nullptr, nullptr, &w))) return false; Zeiger<IMFMediaType> aus, ein; DWORD s = 0; if (FAILED (m.typ (&aus)) || FAILED (m.typ (&ein))) return false;
        aus->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); aus->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC); aus->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); aus->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate); aus->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); aus->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) kbit * 125);
        // 16 bit is what the encoder of Windows takes. Its decoder cuts at full scale, so everything runs 6 dB lower and is raised again afterwards.
        ein->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); ein->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); ein->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); ein->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate); ein->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); ein->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); ein->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) rate * 4);
        if (FAILED (w->AddStream (aus.p, &s)) || FAILED (w->SetInputMediaType (s, ein.p, nullptr)) || FAILED (w->BeginWriting())) return false;
        std::vector<float> x (2 * 16384); LONGLONG pos = 0;
        for (int n; (n = quelle (x.data(), 16384)) > 0; pos += n)
        {
            Zeiger<IMFMediaBuffer> b; Zeiger<IMFSample> p; BYTE* d = nullptr; if (FAILED (m.puffer ((DWORD) n * 4, &b)) || FAILED (m.probe (&p)) || FAILED (b->Lock (&d, nullptr, nullptr))) return false;
            auto* o = reinterpret_cast<short*> (d); for (int i = 0; i < 2 * n; ++i) { const float v = x[(size_t) i] * 16384.0f; o[i] = (short) std::clamp (v < 0 ? v - 0.5f : v + 0.5f, -32768.0f, 32767.0f); } b->Unlock(); b->SetCurrentLength ((DWORD) n * 4);
            p->AddBuffer (b.p); p->SetSampleTime (pos * 10000000 / rate); p->SetSampleDuration ((LONGLONG) n * 10000000 / rate); if (FAILED (w->WriteSample (s, p.p))) return false;
        }
        if (FAILED (w->Finalize())) return false;
    }
    Zeiger<IMFSourceReader> r; if (FAILED (m.leser (datei.c_str(), nullptr, &r))) return false; Zeiger<IMFMediaType> t; if (FAILED (m.typ (&t))) return false; t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
    constexpr auto strom = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM; if (FAILED (r->SetCurrentMediaType (strom, nullptr, t.p))) return false; Zeiger<IMFMediaType> ist; UINT32 ka = 0; if (FAILED (r->GetCurrentMediaType (strom, &ist)) || FAILED (ist->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &ka)) || ka != 2) return false;
    bool etwas = false; std::vector<float> laut;
    for (;;)
    {
        DWORD f = 0; Zeiger<IMFSample> p; if (FAILED (r->ReadSample (strom, 0, nullptr, &f, nullptr, &p)) || (f & MF_SOURCE_READERF_ERROR) != 0) return false; if ((f & MF_SOURCE_READERF_ENDOFSTREAM) != 0) return etwas; if (! p) continue;
        Zeiger<IMFMediaBuffer> b; BYTE* d = nullptr; DWORD n = 0; if (FAILED (p->ConvertToContiguousBuffer (&b)) || FAILED (b->Lock (&d, nullptr, &n))) return false; laut.resize (n / 4); for (size_t i = 0; i < laut.size(); ++i) laut[i] = 2 * reinterpret_cast<const float*> (d)[i]; const bool weiter = ziel (laut.data(), (int) (n / 8)); b->Unlock(); etwas = true; if (! weiter) return false;
    }
}
#else
bool aacProbe (const std::wstring&, int, int, const std::function<int (float*, int)>&, const std::function<bool (const float*, int)>&) { return false; }
#endif
