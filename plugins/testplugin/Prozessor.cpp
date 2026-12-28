#include "Prozessor.h"
#include "Bedienfeld.h"
using namespace Verzeichnis;

TestProzessor::TestProzessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo()))
{
    platz = belege (besitzer);
    if (platz >= 0) kopf().plaetze[platz].art.store (artTestplugin);
    hostDaten.setzePlatz (platz);
    veroeffentlicheIds();
    startTimer (500);
}

TestProzessor::~TestProzessor()
{
    stopTimer();
    hostDaten.setzePlatz (-1);
    gibFrei (platz, besitzer);
}

void TestProzessor::timerCallback()
{
    if (platz >= 0) kopf().plaetze[platz].herzschlag.store (juce::Time::getMillisecondCounter());
}

void TestProzessor::veroeffentlicheIds()
{
    if (platz < 0) return;
    const juce::ScopedLock l (idSperre);
    auto& p = kopf().plaetze[platz];
    p.projektId.schreibe (projektId.toRawUTF8());
    p.instanzId.schreibe (instanzId.toRawUTF8());
}

void TestProzessor::prepareToPlay (double rate, int block)
{
    if (platz < 0) return;
    auto& p = kopf().plaetze[platz];
    p.abtastrate.store (juce::roundToInt (rate));
    p.blockgroesse.store (block);
    p.bits.store (isUsingDoublePrecision() ? 64 : 32);
    p.kanaele.store (getMainBusNumInputChannels());
}

bool TestProzessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet();
    return a == l.getMainInputChannelSet() && (a == juce::AudioChannelSet::mono() || a == juce::AudioChannelSet::stereo());
}

// input = output, bit for bit
template <typename T> void TestProzessor::leereUebrige (juce::AudioBuffer<T>& b)
{
    for (int c = getTotalNumInputChannels(); c < b.getNumChannels(); ++c) b.clear (c, 0, b.getNumSamples());
}
void TestProzessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { leereUebrige (b); }
void TestProzessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { leereUebrige (b); }

void TestProzessor::getStateInformation (juce::MemoryBlock& m)
{
    const juce::ScopedLock l (idSperre);
    juce::XmlElement x ("SpatzelinoTestplugin");
    x.setAttribute ("format", 1);
    x.setAttribute ("projektId", projektId);
    x.setAttribute ("instanzId", instanzId);
    copyXmlToBinary (x, m);
}

void TestProzessor::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n);
    if (x == nullptr || ! x->hasTagName ("SpatzelinoTestplugin")) return;
    {
        const juce::ScopedLock l (idSperre);
        projektId = x->getStringAttribute ("projektId", projektId).substring (0, 39);
        instanzId = x->getStringAttribute ("instanzId", instanzId).substring (0, 39);
    }
    veroeffentlicheIds();
    if (platz >= 0) kopf().plaetze[platz].ausProjektGeladen.store (1);
}

juce::AudioProcessorEditor* TestProzessor::createEditor() { return new TestBedienfeld (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestProzessor(); }
