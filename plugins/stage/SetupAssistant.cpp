#include "SetupAssistant.h"
#include "SharedStage.h"
#include "StageTemplates.h"
#include <set>

namespace
{
    juce::String T (const char* text) { return juce::String::fromUTF8 (text); }
    const juce::Colour panelBg   { 0xf0181a21 };
    const juce::Colour lineCol   { 0xff3a3d4a };
    const juce::Colour textCol   { 0xffd8dae3 };
    const juce::Colour accentCol { 0xffb48cdc };
    const juce::Colour levelCol[3] = { juce::Colour (0xff6fa8dc), juce::Colour (0xffe0a040), juce::Colour (0xffe0565b) };
    const char* busLetters[Shm::numBuses] = { "A", "B", "C", "D", "E", "F", "G", "H" };

    juce::String slotName (int i)
    {
        if (auto* p = SharedStage::get().findBySlot (i)) return p->getDisplayName();
        const auto n = Shm::readName (Shm::region().slots[i]);
        return n.isNotEmpty() ? n : T ("Spur ") + juce::String (i + 1);
    }

    // a change for an instance: the parameter (this program) or the command mailbox (other programs)
    void apply (int slot, std::uint64_t owner, const char* paramId, float value, int cmdMask, std::function<void (Shm::Slot&)> write)
    {
        auto& sl = Shm::region().slots[slot];
        if (sl.ownerId.load() != owner) return;   // the instance is gone: never touch another one
        if (auto* p = SharedStage::get().findBySlot (slot))
        {
            p->setParameterValue (paramId, value);
            return;
        }
        if (cmdMask == 0) return;
        if (write) write (sl);
        sl.cmdMask.fetch_or (cmdMask);
        sl.cmdSeq.fetch_add (1);
    }

    int freeBus (int except)
    {
        for (int b = 0; b < Shm::numBuses; ++b)
            if (b != except && ! Shm::busAlive (b))
            {
                bool usedByReturn = false;   // another (secondary) return may already wait on it
                for (int i = 0; i < Shm::maxSlots; ++i)
                {
                    const auto& s = Shm::region().slots[i];
                    if (Shm::isAlive (s) && s.mode.load() == 1 && s.bus.load() == b) usedByReturn = true;
                }
                if (! usedByReturn) return b;
            }
        return -1;
    }
}

namespace SetupCheck
{
int countAtLeast (const std::vector<Issue>& v, int level)
{
    int n = 0;
    for (auto& i : v) if (i.level >= level) ++n;
    return n;
}

std::vector<Issue> run (SpatzelinoStageProcessor& self, std::function<void()> openAssistant)
{
    std::vector<Issue> out;
    auto& h = Shm::region();
    juce::StringArray soloNames, noReturnNames;
    std::vector<std::pair<int, std::uint64_t>> soloSlots;
    std::set<int> rates;
    int tracks = 0, returns = 0;

    for (int b = 0; b < Shm::numBuses; ++b) if (Shm::busAlive (b)) ++returns;

    for (int i = 0; i < Shm::maxSlots; ++i)
    {
        const auto& sl = h.slots[i];
        if (! Shm::isAlive (sl)) continue;
        const auto owner = sl.ownerId.load();
        const int mode = sl.mode.load(), flags = sl.flags.load();
        const auto name = slotName (i);
        const bool other = SharedStage::get().findBySlot (i) == nullptr;
        const juce::String where = other ? T (" (anderes Programm)") : juce::String();
        if (sl.sampleRate.load() > 0) rates.insert (sl.sampleRate.load());

        if (flags & Shm::flagMonoCheck)
            out.push_back ({ problem, T ("Mono-Abhören ist an: ") + name + where,
                             T ("Der Ausgang dieser Spur ist mono – auch im Export."), T ("Mono aus"),
                             [i, owner] { apply (i, owner, "monoCheck", 0.0f, 256, {}); } });
        if (flags & Shm::flagCompare)
            out.push_back ({ warning, T ("A/B-Original aktiv: ") + name + where,
                             T ("Zu hören ist das unbearbeitete Signal, ohne Position und ohne Hall-Feed."), T ("A/B aus"),
                             [i, owner] { apply (i, owner, "compare", 0.0f, 512, {}); } });
        if (flags & Shm::flagNanCaught)
            out.push_back ({ warning, T ("Ungültige Samples abgefangen: ") + name + where,
                             T ("NaN/Inf im Signal – Spatzelino hat kurz stummgeschaltet und neu begonnen. Ursache ist meist ein Plugin davor."), {}, {} });

        if (mode == 0)
        {
            ++tracks;
            if (sl.solo.load() == 1) { soloNames.add (name); soloSlots.push_back ({ i, owner }); }
            if (flags & Shm::flagLevelOff)
                out.push_back ({ warning, name + T (": Spatzelino-Pegel steht auf Aus") + where,
                                 T ("Weder Direktsignal noch Hall sind zu hören."), T ("Auf 0 dB"),
                                 [i, owner] { apply (i, owner, "level", 0.0f, 2048, [] (Shm::Slot& s) { s.cmdLevel.store (0.0f); }); } });
            const bool cubase = (flags & Shm::flagCubaseSends) != 0, revOff = (flags & Shm::flagReverbOff) != 0;
            juce::StringArray deadBuses;
            int deadMask = 0;
            bool anySend = false, anyRoomSend = false;
            for (int b = 0; b < Shm::numBuses; ++b)
                // the factory default (Send A 0 dB) is no decision of the user: no warning for it
                if (sl.sendDb[b].load() > -60.0f && ! (b == 0 && sl.sendDb[b].load() == 0.0f))
                {
                    anySend = true;
                    if (! Shm::busAlive (b)) { deadBuses.add (busLetters[b]); deadMask |= 1 << b; }
                    else if (h.bus[b].busType.load() == Shm::busRoom || h.bus[b].busType.load() == Shm::busHall) anyRoomSend = true;
                }
            if (! cubase && ! revOff && returns > 0 && ! deadBuses.isEmpty())
                out.push_back ({ warning, name + T (": Send an Bus ") + deadBuses.joinIntoString (", ") + T (" – dort ist kein Hall-Return") + where,
                                 T ("Dieser Send wirkt nicht. Auf dem Bus einen Hall-Return anlegen oder den Send ausschalten."), T ("Send aus"),
                                 [i, owner, deadMask]
                                 {
                                     auto& s = Shm::region().slots[i];
                                     if (s.ownerId.load() != owner) return;
                                     for (int b = 0; b < Shm::numBuses; ++b)
                                         if (deadMask & (1 << b))
                                         {
                                             if (auto* p = SharedStage::get().findBySlot (i)) p->setParameterValue (Shm::sendParamIds[b], -60.0f);
                                             else { s.cmdSend[b].store (-60.0f); s.cmdSendMask.fetch_or (1 << b); s.cmdSeq.fetch_add (1); }
                                         }
                                 } });
            if (returns == 0 && ! cubase && ! revOff && anySend)
                noReturnNames.add (name);
            if (cubase && anySend)
                out.push_back ({ info, name + T (": Hall über Cubase-Sends") + where,
                                 T ("Die Spatzelino-Sends dieser Spur haben dann keine Wirkung (kein Pre-Delay nach Entfernung). Absicht? Sonst auf den Spatzelino-Weg umstellen."),
                                 other ? juce::String() : T ("Spatzelino-Weg"),
                                 other ? std::function<void()>() : [i, owner] { apply (i, owner, "reverbRouting", 0.0f, 0, {}); } });
            if (! cubase && ! revOff && returns > 0 && anySend && ! anyRoomSend && deadBuses.isEmpty())
                out.push_back ({ info, name + T (": nur Plate/Effekt-Hall – Reflexionen aus dem Standard-Raum (Club)") + where,
                                 T ("Für Reflexionen aus deinem Raum einen Send an einen Return vom Typ Raum oder Hall geben."), {}, {} });
            if (flags & Shm::flagPhaseFlipped)
                out.push_back ({ info, name + T (": Phasen-Schutz hat ein Band umgepolt") + where,
                                 T ("Gut für die Mono-Summe. Ursache prüfen (Mikrofon-Polung, Abstände)."), {}, {} });
            if (flags & Shm::flagHeightNoHf)
                out.push_back ({ info, name + T (": Höhe eingestellt, aber kaum Höhen im Klang") + where,
                                 T ("Die Höhe wirkt über die Klangfarbe oberhalb ~4 kHz – bei dumpfen Klängen ist sie kaum hörbar."), {}, {} });
            if (flags & Shm::flagDoppler)
                out.push_back ({ info, name + T (": Doppler an (+50 ms Latenz)") + where,
                                 T ("Cubase gleicht die Latenz aus. Beim Einspielen mit Direkt-Monitoring auf dieser Spur stört sie."),
                                 other ? juce::String() : T ("Doppler aus"),
                                 other ? std::function<void()>() : [i, owner] { apply (i, owner, "dopplerOn", 0.0f, 0, {}); } });
        }
        else if (mode == 1)
        {
            const int bus = juce::jlimit (0, Shm::numBuses - 1, sl.bus.load());
            if (auto* r = SharedStage::get().findBySlot (i); r != nullptr && r->groessteVerspaetung() > 0)
            {
                juce::StringArray spaet;
                for (int k = 0; k < Shm::maxSlots; ++k)
                    if (r->roomSpaet[(size_t) k].load() > 0 && Shm::isAlive (h.slots[k])) spaet.add (slotName (k));
                if (! spaet.isEmpty())
                    out.push_back ({ warning, name + T (": Hall kommt ") + juce::String (1000.0 * r->groessteVerspaetung() / juce::jmax (1.0, r->getSampleRate()), 1).replaceCharacter ('.', ',') + T (" ms zu spät"),
                                     T ("Cubase berechnet diesen Kanal vor den Spuren. In Cubase auf einer der Spuren einen Send auf diesen Kanal anlegen und ausgeschaltet lassen, dann sitzt er exakt. Betrifft: ")
                                         + spaet.joinIntoString (", "), {}, {} });
            }
            if (flags & Shm::flagSecondary)
            {
                const int fb = freeBus (bus);
                out.push_back ({ problem, T ("Zwei Hall-Returns auf Bus ") + busLetters[bus] + T (": ") + name + where,
                                 T ("Nur einer pro Bus ist aktiv – dieser hier ist stumm."),
                                 fb >= 0 ? T ("Auf Bus ") + busLetters[fb] + T (" stellen") : juce::String(),
                                 fb >= 0 ? std::function<void()> ([i, owner, fb] { apply (i, owner, "bus", (float) fb, 1024, [fb] (Shm::Slot& s) { s.cmdBus.store (fb); }); })
                                         : std::function<void()>() });
            }
            if (flags & Shm::flagIrMissing)
                out.push_back ({ warning, T ("Hall ") + busLetters[bus] + T (": Faltung ohne Impulsantwort – der Return ist still") + where,
                                 T ("IR-Datei laden oder die berechnete Faltung nehmen."), other ? juce::String() : T ("Berechnete Faltung"),
                                 other ? std::function<void()>() : [i, owner] { apply (i, owner, "reverbEngine", 1.0f, 0, {}); } });
            if (sl.doubleScore.load() > 0.85f && sl.inputLevel.load() > 1.0e-3f)
                out.push_back ({ warning, T ("Hall ") + busLetters[bus] + T (" bekommt Spuren vermutlich doppelt") + where,
                                 T ("Das Signal der Cubase-Sends folgt genau dem Spatzelino-Feed. Spuren mit Spatzelino-Weg UND einem Cubase-Send auf diesen FX-Kanal: einen der beiden Wege entfernen."), {}, {} });
            if (! (flags & Shm::flagSecondary) && Shm::busAlive (bus) && sl.connected.load() == 0 && sl.inputLevel.load() < 1.0e-4f)
                out.push_back ({ info, T ("Hall ") + busLetters[bus] + T (": keine Spur sendet hierhin") + where,
                                 T ("In den Spuren im Tab „Hall“ den Send ") + busLetters[bus] + T (" aufdrehen – oder im Assistenten alle verbinden."),
                                 openAssistant ? T ("Assistent") : juce::String(), openAssistant });
        }
        else if (mode == 2)
            out.push_back ({ warning, T ("Kopfhörer-Vorschau aktiv: ") + name + where,
                             T ("Nur zum Abhören (Control Room) – nicht monosicher, nicht exportieren."), {}, {} });
    }

    if (! noReturnNames.isEmpty())
        out.push_back ({ info, T ("Noch kein Hall-Return: ") + juce::String (noReturnNames.size()) + T (" Spur(en) haben Hall-Sends"),
                         T ("FX-Kanal in Cubase anlegen, als ersten Insert Spatzelino im Modus „Hall-Return“, danach dein Hall-Plugin (100 % Wet)."),
                         openAssistant ? T ("Anleitung") : juce::String(), openAssistant });
    if (! soloNames.isEmpty())
        out.push_back ({ info, T ("Solo aktiv: ") + soloNames.joinIntoString (", "), T ("Alle anderen Spatzelino-Spuren sind stumm."), T ("Alle Solo aus"),
                         [soloSlots] { for (auto& [i, owner] : soloSlots) apply (i, owner, "solo", 0.0f, 16, [] (Shm::Slot& s) { s.cmdSolo.store (0); }); } });
    if (rates.size() > 1)
    {
        juce::StringArray r;
        for (int v : rates) r.add (juce::String (v / 1000.0, v % 1000 == 0 ? 0 : 1).replaceCharacter ('.', ',') + " kHz");
        out.push_back ({ problem, T ("Unterschiedliche Abtastraten: ") + r.joinIntoString (" / "),
                         T ("Instanzen mit anderer Rate (z. B. ein zweites Programm) werden nicht in den Hall gemischt."), {}, {} });
    }
    if (! Shm::isTrulyShared())
        out.push_back ({ warning, T ("Gemeinsamer Speicher nicht verfügbar"),
                         T ("Nur Instanzen in diesem Programm sehen sich (das Betriebssystem hat den gemeinsamen Speicher verweigert)."), {}, {} });
    (void) self; (void) tracks;
    std::stable_sort (out.begin(), out.end(), [] (const Issue& a, const Issue& b) { return a.level > b.level; });
    return out;
}
}

//==============================================================================
CheckPanel::CheckPanel (SpatzelinoStageProcessor& p, std::function<void()> assistant, std::function<void()> close)
    : proc (p), openAssistant (std::move (assistant)), onClose (std::move (close))
{
    setTitle (T ("Einrichtung prüfen"));
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    for (auto* b : { &assistantButton, &closeButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff23252f));
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }
    assistantButton.setButtonText (T ("Assistent starten"));
    closeButton.setButtonText (T ("Schließen"));
    assistantButton.setTitle (assistantButton.getButtonText());
    closeButton.setTitle (T ("Prüfung schließen"));
    assistantButton.onClick = [this] { if (openAssistant) openAssistant(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    refresh (true);
    startTimer (500);
}

CheckPanel::~CheckPanel() { stopTimer(); }

void CheckPanel::refresh (bool force)
{
    auto issues = SetupCheck::run (proc, openAssistant);
    juce::String key;
    for (auto& i : issues) key << i.level << i.title << i.fixLabel << i.detail << "|";
    if (! force && key == lastKey) return;   // rebuild only when something changed (no flicker)
    lastKey = key;
    rows.clear();
    for (auto& i : issues)
    {
        auto* r = rows.add (new Row());
        r->issue = i;
        r->fixButton.setButtonText (i.fixLabel);
        r->fixButton.setTitle (i.fixLabel + ": " + i.title);
        r->setTitle (i.title);
        r->setDescription (i.detail);
        r->setAccessible (true);
        r->addChildComponent (r->fixButton);   // visible only with a fix (addAndMakeVisible would show it anyway)
        r->fixButton.setVisible (i.fix != nullptr && i.fixLabel.isNotEmpty());
        r->fixButton.setColour (juce::TextButton::buttonColourId, accentCol.darker (0.4f));
        r->fixButton.setMouseClickGrabsKeyboardFocus (false);
        auto fix = i.fix;
        juce::Component::SafePointer<CheckPanel> safe (this);
        r->fixButton.onClick = [fix, safe]
        {
            SharedStage::get().commitUndoPoint();
            if (fix) fix();
            // other programs apply their commands within ~50 ms
            juce::Timer::callAfterDelay (250, [safe] { if (auto* c = safe.getComponent()) c->refresh (true); });
        };
        list.addAndMakeVisible (r);
    }
    resized();
    repaint();
}

void CheckPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    g.setColour (panelBg);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (lineCol);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    g.setColour (textCol);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (T ("Einrichtung prüfen"), r.reduced (14.0f, 10.0f).removeFromTop (20.0f), juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (11.5f));
    g.setColour (textCol.withAlpha (0.6f));
    g.drawText (rows.isEmpty() ? T ("Alles in Ordnung – keine Auffälligkeiten.")
                               : juce::String (rows.size()) + T (" Hinweis(e) – rot = Problem, gelb = Warnung, blau = Info. Gilt für alle Spatzelino-Spuren, auch in anderen Programmen."),
                r.reduced (14.0f, 10.0f).withTrimmedTop (22.0f).removeFromTop (16.0f), juce::Justification::centredLeft);
}

void CheckPanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    r.removeFromTop (44);
    auto bottom = r.removeFromBottom (32);
    closeButton.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    assistantButton.setBounds (bottom.removeFromRight (150));
    r.removeFromBottom (6);
    viewport.setBounds (r);
    const int w = juce::jmax (100, r.getWidth() - viewport.getScrollBarThickness() - 2);
    int y = 0;
    for (auto* row : rows)
    {
        row->setBounds (0, y, w, 52);
        y += 56;
    }
    list.setSize (w, juce::jmax (y, 1));
}

void CheckPanel::Row::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff20222b));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (levelCol[juce::jlimit (0, 2, issue.level)]);
    g.fillRoundedRectangle (r.removeFromLeft (5.0f), 2.0f);
    auto t = getLocalBounds().reduced (12, 5);
    if (fixButton.isVisible()) t.removeFromRight (150);
    g.setColour (textCol);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawFittedText (issue.title, t.removeFromTop (18), juce::Justification::centredLeft, 1, 0.75f);
    g.setColour (textCol.withAlpha (0.7f));
    g.setFont (juce::FontOptions (11.5f));
    g.drawFittedText (issue.detail, t, juce::Justification::topLeft, 2, 0.8f);
}

void CheckPanel::Row::resized()
{
    fixButton.setBounds (getLocalBounds().reduced (8, 11).removeFromRight (140));
}

//==============================================================================
AssistantPanel::AssistantPanel (SpatzelinoStageProcessor& p, std::function<void()> check, std::function<void()> close)
    : proc (p), openCheck (std::move (check)), onClose (std::move (close))
{
    setTitle (T ("Einrichtungs-Assistent"));
    for (auto* b : { &backButton, &nextButton, &closeButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff23252f));
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }
    backButton.setButtonText (T ("Zurück"));
    nextButton.setButtonText (T ("Weiter"));
    closeButton.setButtonText (T ("Schließen"));
    for (auto* b : { &backButton, &nextButton, &closeButton }) b->setTitle (b->getButtonText());
    juce::Component::SafePointer<AssistantPanel> safe (this);
    backButton.onClick = [safe] { juce::MessageManager::callAsync ([safe] { if (auto* a = safe.getComponent()) a->showStep (a->step - 1); }); };
    nextButton.onClick = [safe] { juce::MessageManager::callAsync ([safe] { if (auto* a = safe.getComponent()) a->showStep (a->step + 1); }); };
    closeButton.onClick = [this]
    {
        proc.apvts.state.setProperty ("assistantShown", true, nullptr);
        if (onClose) onClose();
    };
    showStep (0);
}

void AssistantPanel::setParam (const char* id, float value)
{
    SharedStage::get().commitUndoPoint();
    proc.setParameterValue (id, value);
}

void AssistantPanel::showStep (int s)
{
    choices.clear();
    const bool room = proc.isRoomMode();
    const int last = room ? 3 : 0;
    step = juce::jlimit (0, last, s);
    auto add = [this] (const juce::String& label, std::function<void()> action, bool highlight = false)
    {
        auto* b = choices.add (new juce::TextButton (label));
        b->setTitle (label);
        b->setColour (juce::TextButton::buttonColourId, highlight ? accentCol.darker (0.35f) : juce::Colour (0xff2a2d38));
        b->setMouseClickGrabsKeyboardFocus (false);
        // run after the click: the action may rebuild the buttons (and delete this one)
        b->onClick = [action] { juce::MessageManager::callAsync (action); };
        addAndMakeVisible (b);
    };
    juce::Component::SafePointer<AssistantPanel> safe (this);

    if (! room)
    {
        heading = T ("Hall einrichten – so geht es in Cubase");
        juce::StringArray alive;
        for (int b = 0; b < Shm::numBuses; ++b) if (Shm::busAlive (b)) alive.add (Shm::busLabel (b));
        text = T ("1. Projekt › Spur hinzufügen › Effekt: einen FX-Kanal anlegen (z. B. „Raum“, „Hall“, „Plate“).\n"
                  "2. Auf dem FX-Kanal als ERSTEN Insert Spatzelino Stage einfügen, Modus „Hall-Return“ – dort führt dich der Assistent weiter.\n"
                  "3. Danach dein Hall-Plugin (z. B. Valhalla) mit 100 % Wet und Pre-Delay 0.\n"
                  "4. In den Spuren im Tab „Hall“ die Sends A–H aufdrehen. Spatzelino setzt das Pre-Delay pro Spur nach der Entfernung.\n\n")
             + (alive.isEmpty() ? T ("Zurzeit ist kein Hall-Return aktiv.") : T ("Aktive Hall-Returns: ") + alive.joinIntoString (", "));
        add (T ("Einrichtung prüfen"), [safe] { if (auto* a = safe.getComponent()) if (a->openCheck) a->openCheck(); }, true);
    }
    else if (step == 0)
    {
        heading = T ("Schritt 1 von 4 – Was für ein Hall ist das?");
        text = T ("Raum und Hall: Pre-Delay folgt der Entfernung, die frühen Reflexionen kommen aus diesem Raum. "
                  "Plate und Effekt (Delay, Shimmer …): fester Pre-Delay, kein Raum.");
        const int cur = (int) proc.apvts.getRawParameterValue ("busType")->load();
        const char* labels[] = { "Raum (kurz, natürlich)", "Hall (Saal, Kirche)", "Plate (Gesang, Snare)", "Effekt (Delay, Shimmer)" };
        for (int t = 0; t < 4; ++t)
            add (T (labels[t]), [safe, t] { if (auto* a = safe.getComponent()) { a->setParam ("busType", (float) t); a->showStep (1); } }, cur == t);
    }
    else if (step == 1)
    {
        heading = T ("Schritt 2 von 4 – Auf welchem Bus?");
        text = T ("Jeder Hall-Return braucht einen eigenen Bus (A–H). Die Spuren senden über diesen Buchstaben hierhin.");
        const int cur = (int) proc.apvts.getRawParameterValue ("bus")->load();
        const auto& h = Shm::region();
        for (int b = 0; b < Shm::numBuses; ++b)
        {
            juce::String label = juce::String ("Bus ") + "ABCDEFGH"[b];
            const bool mine = h.bus[b].owner.load() == proc.getInstanceId();
            if (mine)                       label << T (" – dieser");
            else if (Shm::busAlive (b))     label << T (" – belegt: ") << Shm::busLabel (b).fromFirstOccurrenceOf (T (" · "), false, false);
            else                            label << T (" – frei");
            add (label, [safe, b] { if (auto* a = safe.getComponent()) { a->setParam ("bus", (float) b); a->showStep (2); } }, b == cur);
        }
    }
    else if (step == 2)
    {
        heading = T ("Schritt 3 von 4 – Wer erzeugt den Hall?");
        text = T ("Externes Hall-Plugin: direkt NACH Spatzelino einfügen und dort  ✓ Mix/Wet 100 %   ✓ Pre-Delay 0 (macht Spatzelino pro Spur)   "
                  "✓ keine eingeschalteten Cubase-Sends von Spuren, die schon über Spatzelino senden (sonst doppelt).\n"
                  "Eingebauter Hall: Faltung, berechnet aus Raumgröße und Material.");
        const int eng = (int) proc.apvts.getRawParameterValue ("reverbEngine")->load();
        add (T ("Externes Hall-Plugin danach"), [safe] { if (auto* a = safe.getComponent()) { a->setParam ("reverbEngine", 0.0f); a->showStep (3); } }, eng == 0);
        const char* rooms[] = { "Eingebaut: Studio", "Eingebaut: Club", "Eingebaut: Saal", "Eingebaut: Kirche" };
        for (int r = 0; r < 4; ++r)
            add (T (rooms[r]), [safe, r] { if (auto* a = safe.getComponent()) { a->setParam ("reverbEngine", 1.0f); a->setParam ("roomType", (float) r); a->showStep (3); } },
                 eng == 1 && (int) proc.apvts.getRawParameterValue ("roomType")->load() == r);
    }
    else
    {
        heading = T ("Schritt 4 von 4 – Spuren verbinden");
        const int b = (int) proc.apvts.getRawParameterValue ("bus")->load();
        text = T ("Alle Spatzelino-Spuren (auch in anderen Programmen) bekommen einen Send an Bus ") + juce::String::charToString ("ABCDEFGH"[juce::jlimit (0, 7, b)])
             + T (". Bestehende bleiben. Oder eine Hall-Vorlage – oder später in jeder Spur im Tab „Hall“.\n"
                  "Damit der Hall exakt sitzt: in Cubase auf einer Spur einen Send auf diesen Kanal anlegen und AUS lassen.");
        add (T ("Alle Spuren: Send −12 dB"), [safe, b]
        {
            SharedStage::get().commitUndoPoint();
            auto& h = Shm::region();
            for (int i = 0; i < Shm::maxSlots; ++i)
            {
                auto& sl = h.slots[i];
                if (! Shm::isAlive (sl) || sl.mode.load() != 0 || sl.sendDb[b].load() > -60.0f) continue;
                if (auto* p = SharedStage::get().findBySlot (i)) p->setParameterValue (Shm::sendParamIds[b], -12.0f);
                else { sl.cmdSend[b].store (-12.0f); sl.cmdSendMask.fetch_or (1 << b); sl.cmdSeq.fetch_add (1); }
            }
            if (auto* a = safe.getComponent()) a->text = T ("Erledigt: alle Spuren senden mit −12 dB an diesen Bus.");
            if (auto* a = safe.getComponent()) a->repaint();
        }, true);
        const auto tpl = StageTemplates::busTemplateNames();
        for (int t = 0; t < tpl.size(); ++t)
            add (T ("Vorlage: ") + tpl[t], [safe, t]
            {
                const auto res = StageTemplates::applyBusTemplate (t);
                if (auto* a = safe.getComponent())
                {
                    a->text = juce::String (res.tracks) + T (" Spur(en) eingestellt.")
                            + (res.missingTypes.isEmpty() ? juce::String() : T (" Fehlende Bus-Typen: ") + res.missingTypes.joinIntoString (", "));
                    a->repaint();
                }
            });
        add (T ("Einrichtung prüfen"), [safe] { if (auto* a = safe.getComponent()) if (a->openCheck) a->openCheck(); });
    }
    backButton.setVisible (room && step > 0);
    nextButton.setVisible (room && step < last);
    resized();
    repaint();
}

void AssistantPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    g.setColour (panelBg);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (accentCol.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 8.0f, 1.2f);
    auto t = getLocalBounds().reduced (18, 14);
    g.setColour (textCol);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (heading, t.removeFromTop (22), juce::Justification::centredLeft);
    t.removeFromTop (4);
    g.setColour (textCol.withAlpha (0.8f));
    g.setFont (juce::FontOptions (12.5f));
    g.drawFittedText (text, t.removeFromTop (110), juce::Justification::topLeft, 8, 0.85f);
}

void AssistantPanel::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    r.removeFromTop (140);
    auto bottom = r.removeFromBottom (32);
    closeButton.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    nextButton.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    backButton.setBounds (bottom.removeFromRight (100));
    r.removeFromBottom (8);
    // choice buttons in a grid of two columns
    const int cols = r.getWidth() > 520 ? 2 : 1;
    const int w = (r.getWidth() - (cols - 1) * 8) / cols;
    for (int i = 0; i < choices.size(); ++i)
        choices[i]->setBounds (r.getX() + (i % cols) * (w + 8), r.getY() + (i / cols) * 36, w, 30);
}
