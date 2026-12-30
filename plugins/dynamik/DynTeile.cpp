#include "DynBedienfeld.h"
using namespace Dyn;
using juce::Justification;
namespace Dynamik
{
namespace C = Look::C;
juce::Colour modulFarbe (int m) { static const juce::uint32 c[module] { 0xffb48cdc, 0xff6fd6c8, 0xffe0a040, 0xff5b9ee0, 0xffe86fae, 0xffa3d65c, 0xfff2994a, 0xff4cc9f0, 0xffe5484d, 0xfff5c33b, 0xff7b6cf6, 0xff9aa1b2 }; return juce::Colour (c[m % module]); }
juce::String modulName (const Prozessor& p, int m) { return "M" + juce::String (m + 1) + " " + (p.art (m) == artStimme ? juce::String ("Silben") : p.art (m) == artFaerbung ? u (zusatzSkala (zFarbe).wahltext ((int) p.z (m, zFarbe))) : u (festeSkala (artKompressor, rVerhalten).wahltext ((int) p.f (m, rVerhalten)))); }
static juce::String zahl (double v, int stellen) { const auto t = juce::String (std::abs (v), stellen); return (v < 0 && t.getDoubleValue() > 0 ? u ("−") : juce::String()) + t.replaceCharacter ('.', ','); }

// ---------------------------------------------------------------- one value
Feld::Feld (Prozessor& pr) : p (pr) { setRepaintsOnMouseActivity (false); setMouseClickGrabsKeyboardFocus (false); }
void Feld::binde (Bindung n) { eingabe.reset(); b = std::move (n); live = nullptr; gegenlaeufig = nullptr; fremdbestimmt = false; setTooltip (b.skala ? u (b.skala->hilfe) : juce::String()); zuletzt = -1e9; repaint(); }
void Feld::bindeFest (int m, int k) { auto* q = &p; const int i = modulRegler (m, k); const auto& s = festeSkala (k == rArt ? (int) artKompressor : p.skalenArt (m), k); binde ({ &s, [q, m, k] { return q->f (m, k); }, [q, i, m, k] (double v) { if (k == rVerhalten && q->art (m) == artKompressor) { if ((int) v == vEigen) q->oeffneVerhalten (m); else q->waehleVerhalten (m, (int) v); } else q->setzeRegler (i, v); }, i, m, -1, u (s.name) }); }
void Feld::bindeGlobal (int k) { auto* q = &p; const auto& s = globalSkala (k); binde ({ &s, [q, k] { return q->g (k); }, [q, k] (double v) { q->setzeRegler (k, v); }, k, -1, -1, u (s.name) }); }
void Feld::bindeZusatz (int m, int z) { auto* q = &p; const auto& s = zusatzSkala (z); binde ({ &s, [q, m, z] { return q->z (m, z); }, [q, m, z] (double v) { q->setzeZ (m, z, v); }, -1, m, z, u (s.name) }); }
void Feld::anfang() { const int i = b.regler >= 0 ? b.regler : b.zusatz >= 0 && p.freiFuer (b.modul, b.zusatz) >= 0 ? ersterFreier + p.freiFuer (b.modul, b.zusatz) : -1; if (i >= 0) p.regler[(size_t) i]->beginChangeGesture(); }
void Feld::ende() { const int i = b.regler >= 0 ? b.regler : b.zusatz >= 0 && p.freiFuer (b.modul, b.zusatz) >= 0 ? ersterFreier + p.freiFuer (b.modul, b.zusatz) : -1; if (i >= 0) p.regler[(size_t) i]->endChangeGesture(); }
void Feld::setze (double v)
{
    if (! b.setze) return;
    if (fremdbestimmt && b.modul >= 0) p.oeffneVerhalten (b.modul);            // moving a value of the behaviour opens it
    if (b.modul >= 0 && p.art (b.modul) == artKompressor && b.regler == modulRegler (b.modul, rRatio) && v > 0) p.passeSchwelleAn (b.modul);
    b.setze (v); repaint();
}
void Feld::pruefe() { if (! b.lies) return; const double v = b.lies(); const auto l = live ? live() : juce::String(); if (v != zuletzt || l != zuletztLive) { zuletzt = v; zuletztLive = l; repaint(); } }
void Feld::paint (juce::Graphics& g)
{
    if (b.skala == nullptr) return;
    const auto r = getLocalBounds().toFloat(); const double v = b.lies(); const bool drin = isMouseOver() || zieht; const auto farbe = fremdbestimmt ? C::muted : C::value;
    const auto text = u (b.skala->text (v));
    if (b.skala->form == Skala::wahl)
    {
        auto kasten = r.withSizeKeepingCentre (r.getWidth() - 6, 26).withY (r.getY() + (r.getHeight() - 44) * 0.5f);
        g.setColour (C::control.brighter (drin ? 0.12f : 0)); g.fillRoundedRectangle (kasten, 7); g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (kasten.reduced (0.5f), 7, 1);
        g.setFont (Look::font (12.5f, 1)); g.setColour (fremdbestimmt ? C::muted : C::text); g.drawFittedText (text, kasten.reduced (8, 0).toNearestInt(), Justification::centred, 1, 0.7f);
        g.setFont (Look::font (11.5f)); g.setColour (C::muted); g.drawFittedText (b.name, kasten.translated (0, 27).withHeight (16).toNearestInt(), Justification::centred, 1, 0.7f);
        return;
    }
    const float d = juce::jmin (r.getWidth() - 8, r.getHeight() - 34, 52.0f); const auto c = juce::Point<float> (r.getCentreX(), r.getY() + 3 + d / 2); const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f, q = d / 2 - 2;
    const float n = (float) b.skala->norm (v); const bool mitte = b.skala->form == Skala::linear && b.skala->lo < 0 && b.skala->hi > 0; const float n0 = mitte ? (float) b.skala->norm (0) : 0;
    juce::Path bahn, bogen; bahn.addCentredArc (c.x, c.y, q, q, 0, a0, a1, true); g.setColour (C::line.brighter (0.12f)); g.strokePath (bahn, juce::PathStrokeType (3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs (n - n0) > 0.001f) { bogen.addCentredArc (c.x, c.y, q, q, 0, a0 + (a1 - a0) * juce::jmin (n, n0), a0 + (a1 - a0) * juce::jmax (n, n0), true); g.setColour (farbe); g.strokePath (bogen, juce::PathStrokeType (3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    g.setColour (C::control.brighter (drin ? 0.14f : 0.03f)); g.fillEllipse (Rechteck (d * 0.62f, d * 0.62f).withCentre (c));
    const float w = a0 + (a1 - a0) * n; const juce::Point<float> ri (std::sin (w), -std::cos (w)); g.setColour (C::text); g.drawLine ({ c + ri * d * 0.12f, c + ri * d * 0.27f }, 2.2f);
    auto u1 = r.withTop (c.y + d / 2 + 1); g.setFont (Look::font (12.5f, 1)); g.setColour (fremdbestimmt ? C::muted : C::text); g.drawFittedText (text, u1.removeFromTop (15).toNearestInt(), Justification::centred, 1, 0.7f);
    g.setFont (Look::font (11.5f)); const auto l = live ? live() : juce::String(); g.setColour (l.isEmpty() ? C::muted : C::value.withAlpha (0.85f)); g.drawFittedText (l.isEmpty() ? b.name : b.name + " " + l, u1.removeFromTop (15).toNearestInt(), Justification::centred, 1, 0.65f);
    if (b.zusatz >= 0 && p.freiFuer (b.modul, b.zusatz) >= 0) { g.setColour (C::accent); g.fillEllipse (c.x + d / 2 - 3, r.getY() + 2, 5, 5); }
}
void Feld::mouseDown (const juce::MouseEvent& e)
{
    if (b.skala == nullptr) return;
    if (e.mods.isPopupMenu()) { menue(); return; }
    if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { anfang(); setze (b.skala->start); ende(); return; }
    if (b.skala->form == Skala::wahl) { waehle(); return; }
    zieht = true; startNorm = b.skala->norm (b.lies()); if (gegenlaeufig) gegenStart = gegenlaeufig->b.lies(); anfang(); gegen = gegenlaeufig != nullptr && e.mods.isAltDown(); if (gegen) gegenlaeufig->anfang();
}
void Feld::mouseDrag (const juce::MouseEvent& e)
{
    if (! zieht) return;
    const double n = juce::jlimit (0.0, 1.0, startNorm - e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.0004 : 0.004)); double v = b.skala->wert (n);
    if (b.skala->form == Skala::linear && b.skala->stellen <= 1) { const double s = b.skala->stellen == 0 ? 1 : 0.1; v = std::round (v / s) * s; }
    const double alt = b.skala->wert (startNorm); setze (v);
    if (gegen) gegenlaeufig->setze (juce::jlimit (gegenlaeufig->b.skala->lo, gegenlaeufig->b.skala->hi, gegenStart - (v - alt)));
}
void Feld::mouseUp (const juce::MouseEvent& e) { if (zieht) { ende(); if (gegen && gegenlaeufig) gegenlaeufig->ende(); gegen = false; zieht = false; p.merkeStand(); repaint(); } }
void Feld::mouseDoubleClick (const juce::MouseEvent&) { if (b.skala != nullptr && b.skala->form != Skala::wahl) tippe(); }
void Feld::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (b.skala == nullptr || b.skala->form == Skala::wahl) return;
    anfang(); setze (b.skala->wert (juce::jlimit (0.0, 1.0, b.skala->norm (b.lies()) + w.deltaY * (e.mods.isShiftDown() ? 0.01 : 0.08)))); ende();
}
void Feld::tippe()
{
    eingabe = std::make_unique<juce::TextEditor>(); auto& t = *eingabe; addAndMakeVisible (t); t.setBounds (getLocalBounds().withSizeKeepingCentre (getWidth() - 4, 26)); t.setJustification (Justification::centred); t.setFont (Look::font (13, 1)); t.setText (u (b.skala->text (b.lies())), false); t.selectAll(); t.grabKeyboardFocus();
    const auto fertig = [this] (bool nehmen) { if (! eingabe) return; const auto s = eingabe->getText().toStdString(); auto weg = std::shared_ptr<juce::TextEditor> (eingabe.release()); juce::MessageManager::callAsync ([weg] {}); weg->setVisible (false); double v = 0; if (nehmen && b.skala->lies (s, v)) { anfang(); setze (v); ende(); p.merkeStand(); } repaint(); };
    t.onReturnKey = [fertig] { fertig (true); }; t.onEscapeKey = [fertig] { fertig (false); }; t.onFocusLost = [fertig] { fertig (true); };
}
void Feld::waehle()
{
    juce::PopupMenu m; m.setLookAndFeel (&Look::shared()); const int jetzt = (int) b.lies(); for (int i = 0; i < b.skala->anzahl(); ++i) m.addItem (i + 1, u (b.skala->wahltext (i)), true, i == jetzt);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()), [this, s = juce::Component::SafePointer<Feld> (this)] (int r) { if (s && r > 0) { anfang(); setze (r - 1); ende(); p.merkeStand(); } });
}
void Feld::menue()
{
    juce::PopupMenu m; m.setLookAndFeel (&Look::shared()); m.addSectionHeader (b.name); const bool zahlen = b.skala->form != Skala::wahl;
    m.addItem (1, "Wert eintippen", zahlen); m.addItem (2, u ("Zurück auf den Startwert"));
    int i = b.regler; const int fr = b.zusatz >= 0 ? p.freiFuer (b.modul, b.zusatz) : -1; if (fr >= 0) i = ersterFreier + fr;
    if (b.zusatz >= 0) m.addItem (3, fr >= 0 ? u ("Automation entfernen (Platz ") + juce::String (fr + 1) + ")" : u ("Für Automation in Cubase freigeben"));
    if (i >= 0) { const int cc = p.controllerFuer (i); m.addSeparator(); m.addItem (4, p.lerntController() == i ? juce::String ("Wartet auf einen Controller ...") : juce::String ("Controller zuweisen (MIDI)")); if (cc >= 0) m.addItem (5, "Controller " + juce::String (cc) + u (" lösen")); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, i, fr, s = juce::Component::SafePointer<Feld> (this)] (int r)
    {
        if (! s) return;
        if (r == 1) tippe(); else if (r == 2) { anfang(); setze (b.skala->start); ende(); p.merkeStand(); } else if (r == 3) { if (fr >= 0) p.loeseFrei (fr); else p.belegeFrei (b.modul, b.zusatz); p.merkeStand(); repaint(); } else if (r == 4) p.lerneController (i); else if (r == 5) p.vergissController (i);
    });
}

// ---------------------------------------------------------------- history
void Bild::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { sekunden = juce::jlimit (0.02, 30.0, sekunden * std::exp2 (-w.deltaY * 2)); repaint(); }
void Bild::mouseDown (const juce::MouseEvent& e) { if (e.x > getWidth() - 60) skalaWahl = (skalaWahl + 1) % 4; repaint(); }
void Bild::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); Look::card (g, r); auto f = r.reduced (14, 10); f.removeFromTop (24); f.removeFromRight (44); if (ganzerSong) { maleSong (g, f); return; }
    auto* bild = p.verlaufBild.load(); if (bild == nullptr) return;
    static const double spanne[] = { 9, 24, 48, 90 }; const double umfang = spanne[skalaWahl], unten = -60; auto welle = f.removeFromTop (f.getHeight() * 0.45f); f.removeFromTop (6); const auto regel = f;
    g.setFont (Look::font (10.5f)); g.setColour (C::muted);
    for (int i = 0; i <= 3; ++i) { const float y = regel.getY() + regel.getHeight() * (float) i / 3; g.setColour (C::line.withAlpha (0.7f)); g.drawHorizontalLine ((int) y, regel.getX(), regel.getRight()); g.setColour (C::muted); g.drawText (i == 0 ? "0 dB" : u ("−") + zahl (umfang * i / 3, umfang < 20 && i < 3 ? 0 : 0), Rechteck (regel.getRight() + 5, y - 7, 44, 14), Justification::centredLeft); }
    for (double d : { 0.0, -20.0, -40.0 }) g.drawText (zahl (d, 0), Rechteck (welle.getRight() + 5, welle.getY() + welle.getHeight() * (float) (d / unten) - 7, 44, 14), Justification::centredLeft);
    if (! steht) gehalten = p.spalte.load (std::memory_order_acquire);
    // Drawn column by column into a picture of its own: faster than long outlines
    const float sk = juce::jlimit (0.5f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const int w = juce::jmax (1, juce::roundToInt (f.getWidth() * sk)), h = juce::jmax (1, juce::roundToInt ((regel.getBottom() - welle.getY()) * sk));
    if (puffer.getWidth() != w || puffer.getHeight() != h) puffer = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType()); else puffer.clear (puffer.getBounds());
    const std::int64_t bis = gehalten, zeigen = std::max<std::int64_t> (8, (std::int64_t) (sekunden * Prozessor::jeSekunde)); const double jePixel = (double) zeigen / w; bool moduleDa[module] {}; for (int m = 0; m < module; ++m) moduleDa[m] = p.art (m) != artLeer;
    const float hw = welle.getHeight() * sk, y0 = (regel.getY() - welle.getY()) * sk, hr = regel.getHeight() * sk; double tiefste = 0; float tiefX = 0; bool offen = false;
    {
        juce::Image::BitmapData d (puffer, juce::Image::BitmapData::readWrite);
        const auto strich = [&d, h] (int x, float oben, float unten, juce::Colour c) { const int a = std::max (0, (int) std::floor (oben)), z = std::min (h - 1, (int) std::ceil (unten) - 1); const auto roh = c.getPixelARGB(); for (int y = a; y <= z; ++y) { const float deckt = std::min ((float) y + 1, unten) - std::max ((float) y, oben); auto* q = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y)); if (deckt >= 1) q->blend (roh); else if (deckt > 0) q->blend (roh, (juce::uint32) (deckt * 255)); } };
        const auto yW = [&] (float db) { return hw * (float) juce::jlimit (0.0, 1.0, db / unten); }; const auto yG = [&] (float gr) { return y0 + hr * (float) juce::jlimit (0.0, 1.0, -gr / umfang); };
        // several columns per pixel: fixed places of the song, otherwise the picture flickers while scrolling
        const std::int64_t raster = std::max<std::int64_t> (1, (std::int64_t) std::floor (jePixel)), erste = std::max<std::int64_t> (0, bis - Prozessor::spalten + 64); float va = -1, vs = -1; const float dick = 1.6f * sk; const juce::Colour grau (0xff3a4056), hell = C::text.withAlpha (0.55f);
        for (int x = 0; x < w; ++x)
        {
            const auto bisHier = bis - (std::int64_t) ((w - 1 - x) * jePixel); const std::int64_t i0 = std::max (erste, (bisHier - raster) / raster * raster), i1 = std::min (bis, i0 + raster); if (bisHier - raster < erste || i1 <= i0) continue;
            float e = -200, a = -200, s = 0, mm[module] {}; for (auto k = i0; k < i1; ++k) { const auto& c = bild[k % Prozessor::spalten]; e = juce::jmax (e, c.ein.load (std::memory_order_relaxed)); a = juce::jmax (a, c.aus.load (std::memory_order_relaxed)); s = juce::jmin (s, c.gr.load (std::memory_order_relaxed)); for (int m = 0; m < module; ++m) if (moduleDa[m]) mm[m] = juce::jmin (mm[m], c.m[m].load (std::memory_order_relaxed)); }
            offen = true; strich (x, yW (e), hw, grau); const float ya = yW (a), ys = yG (s); if (va < 0) { va = ya; vs = ys; } strich (x, juce::jmin (ya, va) - 0.6f * sk, juce::jmax (ya, va) + 0.6f * sk, hell);
            for (int m = 0; m < module; ++m) if (moduleDa[m] && mm[m] < -0.01f) { const float y = yG (mm[m]); strich (x, y0, y, modulFarbe (m).withAlpha (0.4f)); strich (x, y - sk, y, modulFarbe (m).withAlpha (0.8f)); }
            strich (x, juce::jmin (ys, vs) - dick / 2, juce::jmax (ys, vs) + dick / 2, juce::Colours::white); va = ya; vs = ys; if (s < tiefste) { tiefste = s; tiefX = f.getX() + (float) x / sk; }
        }
    }
    g.setColour (juce::Colours::white); g.drawImage (puffer, Rechteck (f.getX(), welle.getY(), f.getWidth(), regel.getBottom() - welle.getY()));
    if (offen && tiefste < -0.1) { const auto t = zahl (tiefste, 1) + " dB"; g.setFont (Look::font (11.5f, 1)); const float y = regel.getY() + regel.getHeight() * (float) juce::jlimit (0.0, 1.0, -tiefste / umfang); g.fillEllipse (Rechteck (5, 5).withCentre ({ tiefX, y })); g.drawText (t, Rechteck (juce::jlimit (f.getX(), f.getRight() - 60, tiefX - 30), juce::jmin (y + 3, regel.getBottom() - 14), 60, 14), Justification::centred); }
    if (! offen) { g.setFont (Look::font (13)); g.setColour (C::muted); g.drawText (u ("Spiele den Song ab, dann siehst du hier, was jedes Modul tut."), regel, Justification::centred); }
    g.setFont (Look::font (10.5f)); g.setColour (C::muted); g.drawText (sekunden >= 1 ? zahl (sekunden, sekunden < 10 ? 1 : 0) + " s" : juce::String (juce::roundToInt (sekunden * 1000)) + " ms", Rechteck (f.getX() + 2, r.getY() + 10, 80, 18), Justification::centredLeft);
}
void Bild::maleSong (juce::Graphics& g, Rechteck f)
{
    int bis = 0; for (int i = Prozessor::songSpalten - 1; i >= 0; --i) if (p.song[(size_t) i].ein.load() > -199) { bis = i + 1; break; }
    auto welle = f.removeFromTop (f.getHeight() * 0.45f); f.removeFromTop (6); if (bis < 10) { g.setFont (Look::font (13)); g.setColour (C::muted); g.drawText (u ("Spiele den Song einmal ab, dann steht hier die Regelung von Anfang bis Ende."), f, Justification::centred); return; }
    const int w = (int) f.getWidth(); double tief = 3; std::vector<std::pair<float, int>> stellen; juce::Path pe, pg; pe.startNewSubPath (f.getX(), welle.getBottom()); std::vector<float> gr ((size_t) w);
    for (int x = 0; x < w; ++x) { const int a = (int) ((std::int64_t) x * bis / w), b = std::max (a + 1, (int) ((std::int64_t) (x + 1) * bis / w)); float e = -200, s = 0; for (int i = a; i < b; ++i) { e = juce::jmax (e, p.song[(size_t) i].ein.load()); s = juce::jmin (s, p.song[(size_t) i].gr.load()); } pe.lineTo (f.getX() + (float) x, welle.getY() + welle.getHeight() * juce::jlimit (0.0f, 1.0f, e / -60)); gr[(size_t) x] = s; tief = std::max (tief, (double) -s); }
    pe.lineTo (f.getRight(), welle.getBottom()); pe.closeSubPath(); g.setColour (juce::Colour (0xff3a4056)); g.fillPath (pe);
    pg.startNewSubPath (f.getX(), f.getY()); for (int x = 0; x < w; ++x) pg.lineTo (f.getX() + (float) x, f.getY() + f.getHeight() * (float) (-gr[(size_t) x] / tief)); pg.lineTo (f.getRight(), f.getY()); pg.closeSubPath(); g.setColour (C::accent.withAlpha (0.55f)); g.fillPath (pg);
    // the five strongest places, at least five seconds apart
    std::vector<std::pair<float, int>> n; for (int i = 0; i < bis; ++i) if (const float q = p.song[(size_t) i].gr.load(); q < -0.5f) n.push_back ({ q, i }); std::sort (n.begin(), n.end()); std::vector<int> gut; for (auto& [wert, i] : n) { if (gut.size() >= 5) break; bool nah = false; for (int k : gut) nah |= std::abs (k - i) < std::max (50, bis / 10); if (! nah) gut.push_back (i); }
    g.setFont (Look::font (11, 1)); g.setColour (C::text); for (int i : gut) { const float x = f.getX() + (float) i / (float) bis * f.getWidth(), y = f.getY() + f.getHeight() * (float) (-p.song[(size_t) i].gr.load() / tief); const int s = i / 10; g.fillEllipse (Rechteck (6, 6).withCentre ({ x, y })); g.drawText (juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + u ("  −") + zahl (-p.song[(size_t) i].gr.load(), 1), Rechteck (juce::jlimit (f.getX(), f.getRight() - 80, x - 40), juce::jmin (y + 3, f.getBottom() - 14), 80, 14), Justification::centred); }
    const float x = f.getX() + (float) (p.sekunde.load() * 10 / bis) * f.getWidth(); if (x <= f.getRight()) { g.setColour (juce::Colours::white); g.drawVerticalLine ((int) x, welle.getY(), f.getBottom()); }
    g.setFont (Look::font (10.5f)); g.setColour (C::muted); g.drawText ("0 dB", Rechteck (f.getRight() + 5, f.getY() - 7, 44, 14), Justification::centredLeft); g.drawText (u ("−") + zahl (tief, 0), Rechteck (f.getRight() + 5, f.getBottom() - 7, 44, 14), Justification::centredLeft);
}
juce::String Bild::zusammenfassung (int m) const
{
    auto* bild = p.verlaufBild.load(); if (bild == nullptr) return {}; const auto bis = p.spalte.load(); double s = 0, t = 0; int n = 0; for (auto i = std::max<std::int64_t> (0, bis - 10000); i < bis; ++i) { const double q = bild[i % Prozessor::spalten].m[m].load(); if (bild[i % Prozessor::spalten].ein.load() > -60) { s += q; ++n; } t = std::min (t, q); }
    if (n < 200) return {}; if (t > -0.1) return u ("Greift gerade nicht ein."); return u ("Senkt im Schnitt ") + zahl (-s / n, 1) + u (" dB, höchstens ") + zahl (-t, 1) + " dB.";
}

// ---------------------------------------------------------------- curve and filters
float Kurvenbild::xHz (double hz) const { const auto f = flaeche(); return f.getX() + f.getWidth() * (float) (std::log (hz / 20) / std::log (1000.0)); }
double Kurvenbild::hzX (float x) const { const auto f = flaeche(); return juce::jlimit (10.0, 24000.0, 20 * std::pow (1000.0, (double) ((x - f.getX()) / f.getWidth()))); }
void Kurvenbild::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat(); g.setColour (juce::Colour (0xff0f1116)); g.fillRoundedRectangle (r, 10); const auto f = flaeche(); juce::Graphics::ScopedSaveState s (g); g.reduceClipRegion (r.reduced (2).toNearestInt()); g.setFont (Look::font (10)); auto werte = p.modulWerte (modul);
    if (eq)
    {
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) { g.setColour (C::line.withAlpha (0.6f)); g.drawVerticalLine ((int) xHz (hz), f.getY(), f.getBottom()); g.setColour (C::muted); g.drawText (hz < 1000 ? juce::String ((int) hz) : juce::String ((int) hz / 1000) + "k", Rechteck (xHz (hz) + 3, f.getBottom() - 12, 34, 12), Justification::left); }
        const auto y = [&] (double db) { return f.getCentreY() - (float) (db / 36) * f.getHeight() * 0.5f; }; for (double d : { -24.0, -12.0, 0.0, 12.0, 24.0 }) { g.setColour (C::line.withAlpha (d == 0 ? 1.0f : 0.5f)); g.drawHorizontalLine ((int) y (d), f.getX(), f.getRight()); g.setColour (C::muted); g.drawText (zahl (d, 0), Rechteck (f.getRight() - 26, y (d) - 12, 24, 12), Justification::right); }
        // the real filters, built once more for the picture
        juce::Path k; const double fs = juce::jmax (48000.0, p.rate()); SteuerFilter q; Kompressor::baueFilter (werte, fs, q); for (float x = f.getX(); x <= f.getRight(); x += 1.5f) { const float yy = y (juce::jlimit (-60.0, 40.0, q.betragDb (fs, juce::jmin (hzX (x), fs * 0.48), 1))); if (x == f.getX()) k.startNewSubPath (x, yy); else k.lineTo (x, yy); }
        g.setColour (C::value); g.strokePath (k, juce::PathStrokeType (2.2f));
        for (int b = 0; b < eqBaender; ++b) { const int z = zEq + b * 6; const bool an = p.z (modul, z + eTyp) > 0; const auto m = juce::Point<float> (xHz (p.z (modul, z + eHz)), y (p.z (modul, z + eTyp) == eqGlocke || p.z (modul, z + eTyp) == eqLowShelf || p.z (modul, z + eTyp) == eqHighShelf || p.z (modul, z + eTyp) == eqNeigung ? p.z (modul, z + eDb) : 0)); g.setColour (an ? Look::groupPalette (b * 2) : C::line.brighter (0.2f)); const float d = b == band ? 18.0f : 14.0f; g.fillEllipse (Rechteck (d, d).withCentre (m)); g.setColour (an ? juce::Colours::black : C::muted); g.setFont (Look::font (10.5f, 2)); g.drawText (juce::String (b + 1), Rechteck (d, d).withCentre (m), Justification::centred); }
        return;
    }
    const auto xL = [&] (double L) { return f.getX() + f.getWidth() * (float) ((L + 60) / 60); }; const auto yL = [&] (double L) { return f.getBottom() - f.getHeight() * (float) ((L + 60) / 60); };
    for (double d : { -48.0, -36.0, -24.0, -12.0 }) { g.setColour (C::line.withAlpha (0.5f)); g.drawVerticalLine ((int) xL (d), f.getY(), f.getBottom()); g.drawHorizontalLine ((int) yL (d), f.getX(), f.getRight()); g.setColour (C::muted); g.drawText (zahl (d, 0), Rechteck (xL (d) - 14, f.getBottom() - 11, 28, 12), Justification::centred); }
    g.setColour (C::line.brighter (0.3f)); g.drawLine (xL (-60), yL (-60), xL (0), yL (0), 1);
    verhaltenEinsetzen ((int) werte.f[rVerhalten], werte); Kennlinie k; k.schwelle = werte.f[rThreshold]; k.k = werte.f[rRatio]; k.knee = werte.f[rKnee]; k.form = (int) werte.z[zKneeForm]; k.kEnde = werte.f[rRatio] > 0 ? werte.z[zRatioEnde] : 0;
    const auto aus = [&] (double L) { return L + juce::jlimit (-werte.f[rReichweite], werte.z[zAnhebung], k (L) * werte.f[rStaerke] * 0.01) + werte.f[rMakeup]; };
    juce::Path l; for (double L = -60; L <= 0.01; L += 0.5) { if (L == -60) l.startNewSubPath (xL (L), yL (aus (L))); else l.lineTo (xL (L), yL (aus (L))); } g.setColour (modulFarbe (modul)); g.strokePath (l, juce::PathStrokeType (2.6f));
    const double t = werte.f[rThreshold]; g.setColour (C::amber.withAlpha (0.7f)); const float strich[] = { 3, 4 }; g.drawDashedLine ({ xL (t), f.getY(), xL (t), f.getBottom() }, strich, 2, 1);
    g.setColour (C::amber); g.fillEllipse (Rechteck (10, 10).withCentre ({ xL (t), yL (aus (t)) }));
    const double L = p.kette.modulKern[modul].anzeige.pegel.load(), gr = p.kette.modulKern[modul].anzeige.gr.load(); if (L > -60) { g.setColour (C::value); g.fillEllipse (Rechteck (11, 11).withCentre ({ xL (juce::jmin (0.0, L)), yL (juce::jmin (0.0, L + gr + werte.f[rMakeup])) })); }
}
int Kurvenbild::bandBei (juce::Point<float> m) const { int g = -1; float n = 20; for (int b = 0; b < eqBaender; ++b) { const float d = std::abs (xHz (p.z (modul, zEq + b * 6 + eHz)) - m.x); if (d < n) { n = d; g = b; } } return g; }
void Kurvenbild::gesten (bool an) { for (int k : { (int) rThreshold, (int) rRatio }) { auto* r = p.regler[(size_t) modulRegler (modul, k)]; if (an) r->beginChangeGesture(); else r->endChangeGesture(); } }
void Kurvenbild::mouseDown (const juce::MouseEvent& e)
{
    if (eq) { zieht = bandBei (e.position); if (zieht >= 0) { band = zieht; if (bandGewaehlt) bandGewaehlt(); } }
    else { zieht = 0; t0 = p.f (modul, rThreshold); r0 = p.regler[(size_t) modulRegler (modul, rRatio)]->getValue(); gesten (true); }
}
void Kurvenbild::mouseDrag (const juce::MouseEvent& e)
{
    if (zieht < 0 || e.getDistanceFromDragStart() < 3) return; const auto f = flaeche(); const float fein = e.mods.isShiftDown() ? 0.1f : 1;
    if (eq) { const int z = zEq + zieht * 6; if (p.z (modul, z + eTyp) == 0) p.setzeZ (modul, z + eTyp, eqGlocke); p.setzeZ (modul, z + eHz, hzX (e.position.x)); p.setzeZ (modul, z + eDb, juce::jlimit (-36.0, 36.0, std::round ((double) (f.getCentreY() - e.position.y) / f.getHeight() * 72 * 2) / 2)); }
    else { p.setzeRegler (modulRegler (modul, rThreshold), juce::jlimit (-80.0, 0.0, std::round ((t0 + (double) ((float) e.getDistanceFromDragStartX() * fein) / f.getWidth() * 60) * 10) / 10)); p.regler[(size_t) modulRegler (modul, rRatio)]->setValueNotifyingHost ((float) juce::jlimit (0.0, 1.0, r0 + (double) ((float) e.getDistanceFromDragStartY() * fein) * 0.003)); }
    repaint();
}
void Kurvenbild::mouseUp (const juce::MouseEvent&) { if (! eq && zieht >= 0) gesten (false); zieht = -1; p.merkeStand(); }
void Kurvenbild::mouseDoubleClick (const juce::MouseEvent& e) { if (! eq) return; const int b = bandBei (e.position); if (b >= 0) { const int z = zEq + b * 6 + eTyp; p.setzeZ (modul, z, p.z (modul, z) > 0 ? 0 : eqGlocke); p.merkeStand(); repaint(); } }
void Kurvenbild::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { if (! eq) return; const int z = zEq + band * 6 + eQ; p.setzeZ (modul, z, juce::jlimit (0.1, 40.0, p.z (modul, z) * std::exp2 (w.deltaY * 2))); repaint(); }

// ---------------------------------------------------------------- row of modules
std::vector<std::pair<Rechteck, int>> Modulreihe::karten() const
{
    std::vector<std::pair<Rechteck, int>> k; const auto r = p.reihe(); auto f = getLocalBounds().toFloat().reduced (1); auto ganz = f.removeFromRight (150); f.removeFromRight (10); const bool plus = (int) r.size() < module; auto pl = plus ? f.removeFromRight (46) : Rechteck(); if (plus) f.removeFromRight (8);
    const float b = juce::jmin (190.0f, (f.getWidth() + 8) / (float) juce::jmax (1, (int) r.size()) - 8); for (int m : r) { k.push_back ({ f.removeFromLeft (b), m }); f.removeFromLeft (8); } if (plus) k.push_back ({ r.empty() ? pl : pl.withX (k.empty() ? pl.getX() : k.back().first.getRight() + 8), -2 }); k.push_back ({ ganz, -1 }); return k;
}
void Modulreihe::paint (juce::Graphics& g)
{
    for (auto& [r0, m] : karten())
    {
        auto r = r0; if (m == gezogen && bewegt) r = r.withX (r.getX() + zugX); const bool auf = m == offen;
        if (m == -2) { g.setColour (juce::Colour (0xff4a5064)); const float s[] = { 4, 4 }; juce::Path q, w; q.addRoundedRectangle (r.reduced (1), 10); juce::PathStrokeType (1.2f).createDashedStroke (w, q, s, 2); g.fillPath (w); g.setColour (C::muted); g.setFont (Look::font (20)); g.drawText ("+", r, Justification::centred); continue; }
        g.setColour (auf ? juce::Colour (0xff1d1a26) : C::card); g.fillRoundedRectangle (r, 10); g.setColour (auf ? C::accent : C::line); g.drawRoundedRectangle (r.reduced (0.5f), 10, auf ? 1.4f : 1);
        auto t = r.reduced (12, 8);
        if (m == -1) { g.setFont (Look::font (13.5f, 1)); g.setColour (C::text); g.drawText ("Gesamt", t.removeFromTop (18), Justification::left); g.setFont (Look::font (12)); g.setColour (C::muted); g.drawText (zahl (p.kette.grGesamt.load(), 1) + " dB, " + zahl (p.latenzPlay() * 1000 / juce::jmax (1.0, p.rate()), 1) + " ms", t, Justification::left); continue; }
        const bool an = p.f (m, rAn) > 0.5; g.setColour (modulFarbe (m).withAlpha (an ? 1.0f : 0.3f)); g.fillEllipse (t.getX(), t.getY() + 5, 8, 8); if (! an) { g.setColour (C::muted); g.drawEllipse (t.getX(), t.getY() + 5, 8, 8, 1); }
        auto kopf = t.removeFromTop (18).withTrimmedLeft (14); g.setFont (Look::font (13.5f, 1)); g.setColour (an ? C::text : C::muted); const int weg = (int) p.z (m, zWeg); g.drawFittedText (modulName (p, m) + (weg > 0 ? "  || " + juce::String::charToString ((juce::juce_wchar) ('A' + weg - 1)) : juce::String()), kopf.toNearestInt(), Justification::left, 1, 0.7f);
        const bool st = p.art (m) != artKompressor; const float gr = p.art (m) == artFaerbung ? p.kette.farbKern[m].gr.load() : st ? p.kette.stimmKern[m].gr.load() : p.kette.modulKern[m].anzeige.gr.load(); g.setFont (Look::font (12)); g.setColour (C::muted); g.drawFittedText (an ? (! st && p.f (m, rRatio) <= 0 && p.f (m, rVerhalten) != vEigen ? juce::String ("neutral") : zahl (gr, 1) + " dB") : juce::String ("aus"), t.removeFromTop (16).toNearestInt(), Justification::left, 1, 0.8f);
        auto balken = Rechteck (r.getX() + 12, r.getBottom() - 6, r.getWidth() - 24, 2.5f); g.setColour (C::line); g.fillRoundedRectangle (balken, 1); g.setColour (modulFarbe (m)); g.fillRoundedRectangle (balken.withWidth (balken.getWidth() * juce::jlimit (0.0f, 1.0f, an ? std::abs (gr) / 20 : 0)), 1);
    }
}
void Modulreihe::mouseDown (const juce::MouseEvent& e)
{
    gezogen = -9; bewegt = false; for (auto& [r, m] : karten()) if (r.contains (e.position)) gezogen = m; if (gezogen == -9) return;
    if (gezogen == -2)
    {
        gezogen = -9; juce::PopupMenu k; k.setLookAndFeel (&Look::shared()); k.addItem (1, "Kompressor"); k.addItem (2, "Silben, Plosive, Atmer"); k.addItem (3, u ("Färbung"));
        k.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, s2 = juce::Component::SafePointer<Modulreihe> (this)] (int r) { if (! s2 || r == 0) return; if (const int n = p.neuesModul (r == 3 ? (int) artFaerbung : r == 2 ? (int) artStimme : (int) artKompressor); n >= 0) { p.merkeStand(); waehle (n); } }); return;
    }
    if (gezogen >= 0 && ! e.mods.isPopupMenu()) for (auto& [r, m] : karten()) if (m == gezogen && Rechteck (r.getX() + 4, r.getY() + 4, 24, 26).contains (e.position)) { p.setzeRegler (modulRegler (m, rAn), p.f (m, rAn) > 0.5 ? 0 : 1); p.merkeStand(); gezogen = -9; repaint(); return; }
    waehle (gezogen);
    if (gezogen >= 0 && e.mods.isPopupMenu())
    {
        const int m = gezogen; gezogen = -9; juce::PopupMenu k, w; k.setLookAndFeel (&Look::shared()); k.addItem (1, p.f (m, rAn) > 0.5 ? "Ausschalten" : "Einschalten"); k.addItem (2, "Verdoppeln", (int) p.reihe().size() < module); const auto& s = zusatzSkala (zWeg); for (int i = 0; i < s.anzahl(); ++i) w.addItem (10 + i, u (s.wahltext (i)), true, (int) p.z (m, zWeg) == i); k.addSubMenu ("Weg", w); k.addSeparator(); k.addItem (3, u ("Löschen"));
        k.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, m, s2 = juce::Component::SafePointer<Modulreihe> (this)] (int r) { if (! s2 || r == 0) return; if (r == 1) p.setzeRegler (modulRegler (m, rAn), p.f (m, rAn) > 0.5 ? 0 : 1); else if (r == 2) p.verdoppleModul (m); else if (r == 3) { p.loescheModul (m); const auto q = p.reihe(); waehle (q.empty() ? -1 : q.front()); } else p.setzeZ (m, zWeg, r - 10); p.merkeStand(); repaint(); });
    }
}
void Modulreihe::mouseDrag (const juce::MouseEvent& e) { if (gezogen < 0) return; if (std::abs (e.getDistanceFromDragStartX()) > 8) bewegt = true; zugX = (float) e.getDistanceFromDragStartX(); repaint(); }
void Modulreihe::mouseUp (const juce::MouseEvent& e)
{
    if (gezogen >= 0 && bewegt) { int vor = 0; const auto r = p.reihe(); for (auto& [q, m] : karten()) if (m >= 0 && e.position.x > q.getCentreX()) vor = (int) (std::find (r.begin(), r.end(), m) - r.begin()) + 1; p.verschiebe (gezogen, vor); p.merkeStand(); }
    gezogen = -9; bewegt = false; repaint();
}

// ---------------------------------------------------------------- presets
Liste::Liste (Prozessor& pr) : p (pr)
{
    addAndMakeVisible (suche); suche.setTextToShowWhenEmpty (u ("Suchen: Name, Instrument, Stichwort"), C::muted); suche.setFont (Look::font (14)); suche.setJustification (Justification::centredLeft); suche.setIndents (10, 0); suche.onTextChange = [this] { rolle = 0; repaint(); };
    addAndMakeVisible (sichern); sichern.setButtonText ("Als Preset sichern"); sichern.setTooltip (u ("Sichert die ganze Kette. Schwellen werden als Abstand zum Arbeitspegel gemerkt."));
    sichern.onClick = [this]
    {
        auto* w = new juce::AlertWindow ("Preset sichern", u ("Name und Stichwörter"), juce::MessageBoxIconType::NoIcon); dialog = w; w->setLookAndFeel (&Look::shared()); w->addTextEditor ("n", {}, "Name"); w->addTextEditor ("s", {}, u ("Stichwörter")); w->addButton ("Sichern", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, s = juce::Component::SafePointer<Liste> (this)] (int r) { if (r == 1 && s) { Vorlagen::speichere (s->p, w->getTextEditorContents ("n"), w->getTextEditorContents ("s")); s->neu(); } }), true);
    };
    neu();
}
void Liste::neu() { e = Vorlagen::alle(); repaint(); }
juce::StringArray Liste::gruppen() const { juce::StringArray g { "Alle", "Favoriten" }; for (auto& x : e) g.addIfNotAlreadyThere (x.gruppe); return g; }
std::vector<int> Liste::treffer() const
{
    const auto w = juce::StringArray::fromTokens (suche.getText().toLowerCase(), " ", ""); std::vector<int> t;
    for (int i = 0; i < (int) e.size(); ++i) { const auto& x = e[(size_t) i]; if (gruppe == "Favoriten" ? ! Vorlagen::favorit (x.name) : gruppe != "Alle" && x.gruppe != gruppe) continue; const auto alles = (x.name + " " + x.stichworte + " " + x.gruppe).toLowerCase(); bool gut = true; for (auto& q : w) if (q.isNotEmpty() && ! alles.contains (q)) gut = false; if (gut) t.push_back (i); }
    return t;
}
void Liste::resized() { suche.setBounds (180, 14, 420, 32); sichern.setBounds (getWidth() - 174, 14, 160, 32); }
void Liste::paint (juce::Graphics& g)
{
    Look::card (g, getLocalBounds().toFloat()); float y = 16; for (auto& s : gruppen()) { const auto r = Rechteck (12, y, 150, 30); if (s == gruppe) { g.setColour (juce::Colour (0xff2a2438)); g.fillRoundedRectangle (r, 7); } g.setColour (s == gruppe ? C::text : C::muted); g.setFont (Look::font (13.5f, s == gruppe ? 1 : 0)); g.drawText (s, r.reduced (12, 0), Justification::centredLeft); y += 33; }
    juce::Graphics::ScopedSaveState z (g); g.reduceClipRegion (180, 56, getWidth() - 190, getHeight() - 66); y = 56 - rolle; const auto t = treffer();
    for (int i : t) { const auto& x = e[(size_t) i]; const auto r = Rechteck (180, y, (float) getWidth() - 194, 46); if (y > -50 && y < (float) getHeight()) { g.setColour (x.name == zuletzt ? juce::Colour (0xff1d1a26) : C::cardHi); g.fillRoundedRectangle (r, 9); if (x.name == zuletzt) { g.setColour (C::accent); g.drawRoundedRectangle (r.reduced (0.5f), 9, 1); } const bool fav = Vorlagen::favorit (x.name); g.setColour (fav ? C::amber : C::line.brighter (0.4f)); juce::Path st; st.addStar ({ r.getX() + 22, r.getCentreY() }, 5, 4, 8.5f, 0); g.fillPath (st); g.setColour (C::text); g.setFont (Look::font (14, 1)); g.drawText (x.name, r.withTrimmedLeft (44).withTrimmedTop (6).withHeight (18), Justification::left); g.setColour (C::muted); g.setFont (Look::font (12.5f)); g.drawFittedText (x.satz, r.withTrimmedLeft (44).withTrimmedTop (24).withHeight (17).withTrimmedRight (70).toNearestInt(), Justification::left, 1, 0.8f); if (x.eigene) g.drawText (u ("löschen"), r.withTrimmedRight (12), Justification::centredRight); } y += 51; }
    if (t.empty()) { g.setColour (C::muted); g.setFont (Look::font (13.5f)); g.drawText (gruppe == "Favoriten" ? u ("Noch keine Favoriten. Ein Klick auf den Stern merkt ein Preset.") : juce::String ("Nichts gefunden."), Rechteck (180, 70, 600, 24), Justification::left); }
}
void Liste::mouseDown (const juce::MouseEvent& m)
{
    if (m.x < 170) { const int i = (m.y - 16) / 33; const auto g = gruppen(); if (m.y >= 16 && i < g.size()) { gruppe = g[i]; rolle = 0; repaint(); } return; }
    if (m.y < 56) return; const auto t = treffer(); const int i = (int) (((float) m.y - 56 + rolle) / 51); if (i < 0 || i >= (int) t.size()) return; const auto x = e[(size_t) t[(size_t) i]];
    if (m.x < 216) { Vorlagen::setzeFavorit (x.name, ! Vorlagen::favorit (x.name)); repaint(); return; }
    if (x.eigene && m.x > getWidth() - 80) { Vorlagen::loesche (x); neu(); return; }
    Vorlagen::lade (p, x); zuletzt = x.name; repaint(); if (geladen) geladen();
}
void Liste::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { rolle = juce::jlimit (0.0f, juce::jmax (0.0f, (float) treffer().size() * 51 - (float) getHeight() + 70), rolle - w.deltaY * 240); repaint(); }
}
