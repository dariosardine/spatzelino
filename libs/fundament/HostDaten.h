#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Verzeichnis.h"

// Receives everything the VST3 host tells about channel, project and harmony and writes it into
// the slot of the instance. Uses the two hooks from cmake/PatchJuce.cmake.
class HostDaten : public juce::VST3ClientExtensions
{
public:
    void setzePlatz (int p) noexcept { platz.store (p); }

    void setIComponentHandler (Steinberg::FUnknown*) override;
    void setIHostApplication (Steinberg::FUnknown*) override;
    void spatzelinoChannelContext (void* attributeList) override;
    void spatzelinoProcessData (void* processData, int processMode) override;

private:
    Verzeichnis::Platz* p() const noexcept
    {
        const auto i = platz.load();
        return i >= 0 ? &Verzeichnis::kopf().plaetze[i] : nullptr;
    }
    std::atomic<int> platz { -1 };
};
