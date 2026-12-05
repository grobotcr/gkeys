#include "Widgets.h"

namespace GK
{
const juce::Colour strips[8] = { juce::Colour (0xffe8a23a), juce::Colour (0xff3fc7b5), juce::Colour (0xff7aa7ff),
                                 juce::Colour (0xffa98bf0), juce::Colour (0xffe77bb0), juce::Colour (0xff5ec2de),
                                 juce::Colour (0xffc7b2f5), juce::Colour (0xfff08a70) };

static juce::String condensedFamily()
{
    static const juce::String chosen = []
    {
        auto names = juce::Font::findAllTypefaceNames();
        for (auto candidate : { "Avenir Next Condensed", "Bahnschrift SemiCondensed", "Roboto Condensed",
                                "Arial Narrow", "Bahnschrift", "Helvetica Neue" })
            if (names.contains (candidate)) return juce::String (candidate);
        return juce::Font::getDefaultSansSerifFontName();
    }();
    return chosen;
}

juce::Font font (float size, bool bold)
{
    return juce::Font (juce::FontOptions (condensedFamily(), size, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font mono (float size, bool bold)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

void label (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, juce::Justification j)
{
    g.setColour (muted);
    g.setFont (font (12.0f, true).withExtraKerningFactor (0.07f));
    g.drawText (t, r, j, true);
}

void panelBox (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
}
} // namespace GK

// MARK: - FlatButton

void FlatButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    auto c = fill;
    if (down) c = c.darker (0.2f);
    else if (over && c.getAlpha() > 0) c = c.brighter (0.07f);
    g.setColour (c);
    g.fillRoundedRectangle (r, radius);
    if (outline)
    {
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (r, radius, 1.0f);
    }
    if (decorate) decorate (g, r);
    g.setColour (ink);
    g.setFont (GK::font (fontSize, bold));
    g.drawFittedText (getButtonText(), getLocalBounds().reduced (textInset, 0), justification, 2, 1.0f);
}

// MARK: - Fader

void Fader::paint (juce::Graphics& g)
{
    const double fraction = (value - minValue) / juce::jmax (1.0e-9, maxValue - minValue);
    auto b = getLocalBounds().toFloat();
    if (vertical)
    {
        auto trackR = juce::Rectangle<float> (40.0f, b.getHeight()).withCentre (b.getCentre());
        g.setColour (GK::well);
        g.fillRoundedRectangle (trackR, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (trackR.reduced (0.5f), 6.0f, 1.0f);
        auto inner = trackR.reduced (3.0f);
        const float level = inner.getHeight() * (float) fraction;
        g.setColour (fill.withAlpha (0.85f));
        g.fillRoundedRectangle (inner.withTop (inner.getBottom() - level), 4.0f);
        auto capR = juce::Rectangle<float> (52.0f, 10.0f)
                        .withCentre ({ trackR.getCentreX(), juce::jlimit (inner.getY() + 5.0f, inner.getBottom() - 3.0f,
                                                                           inner.getBottom() - level) });
        g.setColour (GK::cap);
        g.fillRoundedRectangle (capR, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (capR, 3.0f, 1.0f);
    }
    else
    {
        auto trackR = juce::Rectangle<float> (b.getWidth() - 12.0f, 8.0f).withCentre (b.getCentre());
        g.setColour (GK::track);
        g.fillRoundedRectangle (trackR, 4.0f);
        const float x = trackR.getWidth() * (float) fraction;
        g.setColour (fill);
        g.fillRoundedRectangle (trackR.withWidth (juce::jmax (8.0f, x)), 4.0f);
        auto capR = juce::Rectangle<float> (12.0f, 28.0f).withCentre ({ trackR.getX() + x, b.getCentreY() });
        g.setColour (GK::cap);
        g.fillRoundedRectangle (capR, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (capR, 3.0f, 1.0f);
    }
}

void Fader::update (const juce::MouseEvent& e)
{
    auto b = getLocalBounds().toFloat();
    double f = vertical ? 1.0 - (e.position.y - 3.0f) / juce::jmax (1.0f, b.getHeight() - 6.0f)
                        : (e.position.x - 6.0f) / juce::jmax (1.0f, b.getWidth() - 12.0f);
    f = juce::jlimit (0.0, 1.0, f);
    value = minValue + f * (maxValue - minValue);
    repaint();
    if (onChange) onChange (value);
}

// MARK: - ChannelStrip

ChannelStrip::ChannelStrip (int i) : index (i)
{
    fader.fill = GK::strips[i];
    fader.onChange = [this] (double v) { layer.volume = v; repaint (valueArea); if (onVolume) onVolume (v); };
    addAndMakeVisible (fader);
    toggle.fontSize = 13.0f;
    toggle.radius = 5.0f;
    toggle.onClick = [this] { if (onToggle) onToggle(); };
    addAndMakeVisible (toggle);
}

void ChannelStrip::setLayer (const gk::Layer& l, const juce::String& st)
{
    layer = l;
    status = st;
    fader.setValue (l.volume);
    toggle.setButtonText (l.muted ? "APAGADO" : "ACTIVO");
    toggle.fill = l.muted ? GK::well : GK::raised;
    toggle.ink = l.muted ? juce::Colour (0xff8a8a8a) : GK::strips[index];
    toggle.repaint();
    setAlpha (l.muted || l.volume <= 0.001 ? 0.5f : 1.0f);
    repaint();
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (30);
    soundArea = r.removeFromTop (50);
    r.removeFromTop (6);
    for (auto& area : effectAreas)
    {
        area = r.removeFromTop (34).reduced (6, 0);
        r.removeFromTop (3);
    }
    toggle.setBounds (r.removeFromBottom (52).reduced (6, 0).withTrimmedBottom (8));
    valueArea = r.removeFromBottom (32);
    fader.setBounds (r.reduced (0, 10));
}

void ChannelStrip::paint (juce::Graphics& g)
{
    g.fillAll (GK::strip);
    g.setColour (GK::strips[index]);
    g.fillRect (headerArea);
    g.setColour (juce::Colour (0xff121212));
    g.setFont (GK::font (13.0f, true).withExtraKerningFactor (0.04f));
    g.drawText (gk::stripNames[index], headerArea.reduced (8, 0), juce::Justification::centredLeft, true);

    auto s = soundArea.reduced (8, 7);
    const bool loading = status == "loading", failed = status.isNotEmpty() && ! loading;
    g.setColour (failed ? GK::panic : GK::text);
    g.setFont (GK::font (14.0f));
    g.drawText (gk::soundName (layer.sound), s.removeFromTop (18), juce::Justification::centredLeft, true);
    g.setColour (GK::muted);
    g.setFont (GK::mono (11.0f));
    const auto format = gk::formatLabel (layer.sound.kind);
    g.drawText (loading ? juce::String::fromUTF8 ("Cargando…") : failed ? juce::String ("No disponible")
                : ! gk::hasSound (layer.sound) ? juce::String::fromUTF8 ("Toca para elegir")
                        : format + " " + gk::midiName (layer.lowKey) + "-" + gk::midiName (layer.highKey),
                s, juce::Justification::centredLeft, true);
    g.setColour (GK::well);
    g.fillRect (soundArea.withTop (soundArea.getBottom() - 1));

    for (int slot = 0; slot < 4; ++slot) paintEffect (g, slot);

    g.setColour (GK::text);
    g.setFont (GK::mono (20.0f, true));
    g.drawText (juce::String (juce::roundToInt (layer.volume * 100.0)), valueArea, juce::Justification::centred);
}

void ChannelStrip::paintEffect (juce::Graphics& g, int slot)
{
    const auto area = effectAreas[(size_t) slot];
    if (area.isEmpty()) return;
    bool empty, on;
    juce::String caption, name;
    if (slot == 0)
    {
        empty = layer.midiEffect.type == gk::midiNone;
        on = layer.midiEffect.on;
        caption = "MIDI";
        name = gk::midiEffectLabel (layer.midiEffect.type);
        if (layer.midiEffect.type == gk::midiArpeggiator)
            caption = juce::String::fromUTF8 ("MIDI · ") + gk::arpRateNames[juce::jlimit (0, 3, layer.midiEffect.rate)];
    }
    else
    {
        const auto& e = layer.effects[(size_t) slot - 1];
        empty = e.type == gk::fxNone;
        on = e.on;
        caption = (e.type == gk::fxHall || e.type == gk::fxSpace) ? juce::String ("Reverb")
                                                                   : "FX " + juce::String (slot);
        name = gk::effectShortLabel (e.type);
    }
    const bool lit = on && ! empty;
    const bool hasKnob = slot > 0 && ! empty;
    auto r = area.toFloat();
    juce::Path shape;
    shape.addRoundedRectangle (r, 5.0f);
    g.saveState();
    g.reduceClipRegion (shape);
    g.setColour (GK::raised);
    g.fillRect (r);
    auto power = r.removeFromLeft (24.0f);
    g.setColour (lit ? GK::strips[index] : GK::well);
    g.fillRect (power);
    g.restoreState();
    if (hasKnob)
    {
        // Rotary knob, three quarters of a turn, like a hardware mixer.
        const auto& fxSlot = layer.effects[(size_t) slot - 1];
        const auto main = gk::effectParams (fxSlot.type).front();
        const double amount = juce::jlimit (0.0, 1.0, gk::effectValue (fxSlot, main.field));
        auto knob = knobArea (slot).toFloat();
        r.removeFromRight (knob.getWidth());
        const auto centre = knob.getCentre();
        const float radius = juce::jmin (knob.getWidth(), knob.getHeight()) * 0.5f - 4.0f;
        const float startAngle = juce::MathConstants<float>::pi * 1.25f;
        const float endAngle = juce::MathConstants<float>::pi * 2.75f;
        const float valueAngle = startAngle + (endAngle - startAngle) * (float) amount;
        juce::Path track, fill;
        track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
        fill.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, valueAngle, true);
        juce::PathStrokeType stroke (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (juce::Colour (0xff343434));
        g.strokePath (track, stroke);
        g.setColour (lit ? GK::strips[index] : GK::muted);
        g.strokePath (fill, stroke);
        g.setColour (juce::Colour (0xff1f1f1f));
        g.fillEllipse (centre.x - radius + 4.0f, centre.y - radius + 4.0f, (radius - 4.0f) * 2.0f, (radius - 4.0f) * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        const auto tip = centre.getPointOnCircumference (radius - 3.0f, valueAngle);
        const auto inner = centre.getPointOnCircumference (radius * 0.25f, valueAngle);
        g.drawLine (juce::Line<float> (inner, tip), 1.8f);
        if (turningSlot == slot) caption = gk::effectValueText (main, amount);
    }
    // Power symbol.
    const auto c = power.getCentre();
    juce::Path symbol;
    symbol.addCentredArc (c.x, c.y + 1.0f, 6.0f, 6.0f, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
    symbol.startNewSubPath (c.x, c.y - 6.0f);
    symbol.lineTo (c.x, c.y);
    g.setColour (lit ? juce::Colour (0xff121212) : GK::muted);
    g.strokePath (symbol, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    auto text = r.reduced (5.0f, 3.0f);
    g.setColour (turningSlot == slot ? GK::strips[index] : GK::muted);
    g.setFont (GK::font (9.5f));
    g.drawText (caption, text.removeFromTop (12.0f), juce::Justification::centredLeft, true);
    g.setColour (empty ? GK::muted : GK::text);
    g.setFont (GK::font (12.5f, true));
    g.drawFittedText (name, text.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 5.0f, 1.0f);
}

juce::Rectangle<int> ChannelStrip::knobArea (int slot) const
{
    return effectAreas[(size_t) slot].withTrimmedLeft (effectAreas[(size_t) slot].getWidth() - 30);
}

void ChannelStrip::mouseDown (const juce::MouseEvent& e)
{
    turningSlot = -1;
    turned = false;
    for (int slot = 1; slot < 4; ++slot)
        if (layer.effects[(size_t) slot - 1].type != gk::fxNone && knobArea (slot).contains (e.getPosition()))
        {
            turningSlot = slot;
            const auto& fxSlot = layer.effects[(size_t) slot - 1];
            turnStart = gk::effectValue (fxSlot, gk::effectParams (fxSlot.type).front().field);
            repaint();
        }
}

void ChannelStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (turningSlot < 0) return;
    turned = true;
    const double value = juce::jlimit (0.0, 1.0, turnStart - e.getDistanceFromDragStartY() / 160.0);
    const double rounded = std::round (value * 100.0) / 100.0;
    auto& fxSlot = layer.effects[(size_t) turningSlot - 1];
    const auto field = gk::effectParams (fxSlot.type).front().field;
    if (std::abs (rounded - gk::effectValue (fxSlot, field)) < 0.005) return;
    gk::setEffectValue (fxSlot, field, rounded);
    repaint();
    if (onEffectAmount) onEffectAmount (turningSlot, rounded);
}

void ChannelStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int slot = 1; slot < 4; ++slot)
    {
        auto& fxSlot = layer.effects[(size_t) slot - 1];
        if (fxSlot.type != gk::fxNone && knobArea (slot).contains (e.getPosition()))
        {
            const auto field = gk::effectParams (fxSlot.type).front().field;
            const double value = gk::effectValue (gk::effectDefaults (fxSlot.type), field);
            gk::setEffectValue (fxSlot, field, value);
            repaint();
            if (onEffectAmount) onEffectAmount (slot, value);
        }
    }
}

void ChannelStrip::mouseUp (const juce::MouseEvent& e)
{
    if (turningSlot >= 0)
    {
        turningSlot = -1;
        repaint();
        return; // the knob does not open the menu
    }
    if (headerArea.contains (e.getPosition()))
    {
        if (onOptions) onOptions (localAreaToGlobal (headerArea));
        else if (onEdit) onEdit();
    }
    else if (soundArea.contains (e.getPosition()))
    {
        if (onChooseSound) onChooseSound();
    }
    else
    {
        for (int slot = 0; slot < 4; ++slot)
        {
            const auto area = effectAreas[(size_t) slot];
            if (! area.contains (e.getPosition())) continue;
            const bool empty = slot == 0 ? layer.midiEffect.type == gk::midiNone
                                         : layer.effects[(size_t) slot - 1].type == gk::fxNone;
            if (e.x < area.getX() + 24 && ! empty)
            {
                if (onToggleEffect) onToggleEffect (slot);
            }
            else if (onOpenEffect)
            {
                onOpenEffect (slot, localAreaToGlobal (area));
            }
        }
    }
}

// MARK: - SongList

void SongList::setSongs (const std::vector<gk::Song>& songs, const juce::String& selectedId)
{
    items = songs;
    selected = selectedId;
    setSize (getWidth(), juce::jmax (1, (int) items.size() * rowHeight));
    repaint();
}

void SongList::paint (juce::Graphics& g)
{
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& song = items[i];
        const bool sel = song.id == selected;
        auto row = juce::Rectangle<int> (0, (int) i * rowHeight, getWidth(), rowHeight);
        if (sel)
        {
            g.setColour (GK::raised);
            g.fillRect (row);
            g.setColour (GK::accent);
            g.fillRect (row.withWidth (3));
        }
        g.setColour (GK::well);
        g.fillRect (row.withTop (row.getBottom() - 1));

        auto r = row.reduced (12, 0);
        g.setColour (sel ? GK::accent : juce::Colour (0xff8a8a8a));
        g.setFont (GK::mono (12.0f));
        g.drawText (juce::String ((int) i + 1).paddedLeft ('0', 2), r.removeFromLeft (32), juce::Justification::centredLeft);

        auto keyBox = r.removeFromRight (36).withSizeKeepingCentre (36, 28);
        g.setColour (sel ? GK::ground : juce::Colour (0xff1c1c1c));
        g.fillRoundedRectangle (keyBox.toFloat(), 4.0f);
        g.setColour (sel ? GK::accent : juce::Colour (0xffbdbdbd));
        g.setFont (GK::font (15.0f, true));
        g.drawText (gk::noteName (song.key), keyBox, juce::Justification::centred);

        g.setColour (GK::text);
        g.setFont (GK::font (16.0f, sel));
        g.drawText (song.title, r.withTrimmedRight (8), juce::Justification::centredLeft, true);
    }
}

void SongList::mouseUp (const juce::MouseEvent& e)
{
    const int row = e.getPosition().y / rowHeight;
    if (row < 0 || row >= (int) items.size()) return;
    if (e.mods.isPopupMenu() || e.getLengthOfMousePress() > 550) // right-click, or long press on a touchscreen
    {
        juce::PopupMenu menu;
        menu.addItem (1, juce::String::fromUTF8 ("Editar canción y sonidos"));
        menu.addItem (2, "Subir", row > 0);
        menu.addItem (3, "Bajar", row < (int) items.size() - 1);
        menu.addSeparator();
        menu.addItem (4, "Eliminar", items.size() > 1);
        juce::Component::SafePointer<SongList> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options(), [safe, row] (int result)
        {
            if (safe == nullptr) return;
            if (result == 1 && safe->onEdit) safe->onEdit (row);
            if (result == 2 && safe->onMove) safe->onMove (row, -1);
            if (result == 3 && safe->onMove) safe->onMove (row, 1);
            if (result == 4 && safe->onDelete) safe->onDelete (row);
        });
        return;
    }
    if (onSelect) onSelect (row);
}

// MARK: - KeyboardView

static const int whiteSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const int blackAfter[5] = { 0, 1, 3, 4, 5 };
static const int blackSteps[5] = { 1, 3, 6, 8, 10 };

void KeyboardView::setSong (const gk::Song* song)
{
    zones.clear();
    if (song != nullptr)
        for (int i = 0; i < 8; ++i)
        {
            auto& l = song->layers[(size_t) i];
            if (gk::hasSound (l.sound) && ! l.muted)
                zones.push_back ({ i, l.lowKey, l.highKey, gk::soundName (l.sound) });
        }
    if (dragZone >= (int) zones.size()) dragZone = -1;
    repaint();
}

float KeyboardView::rowHeight() const
{
    return zones.size() <= 4 ? 24.0f : juce::jmax (17.0f, 104.0f / (float) zones.size());
}

int KeyboardView::preferredHeight() const
{
    return (int) std::ceil ((float) zones.size() * (rowHeight() + 3.0f)) + 6 + 88;
}

juce::Rectangle<float> KeyboardView::keysArea() const
{
    auto b = getLocalBounds().toFloat().reduced (10.0f, 0.0f);
    return b.withTrimmedTop ((float) zones.size() * (rowHeight() + 3.0f) + 6.0f);
}

juce::Rectangle<float> KeyboardView::barArea (size_t row) const
{
    // Channel 1 sits closest to the keys.
    const auto k = keysArea();
    const float h = rowHeight();
    const float y = k.getY() - 6.0f - (float) (row + 1) * (h + 3.0f) + 3.0f;
    const auto& z = zones[row];
    const float left = noteLeft (juce::jmax (z.low, lowestNote));
    const float right = noteRight (juce::jmin (z.high, highestNote));
    return { left, y, juce::jmax (h, right - left), h };
}

static bool isWhite (int note) { const int pc = note % 12; return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11; }
static int whiteIndex (int note)
{
    int index = 0;
    for (int n = KeyboardView::lowestNote; n < note; ++n) if (isWhite (n)) ++index;
    return index;
}

float KeyboardView::noteLeft (int note) const
{
    const auto k = keysArea();
    const float w = k.getWidth() / 36.0f;
    if (note <= lowestNote) return k.getX();
    if (isWhite (note)) return k.getX() + (float) whiteIndex (note) * w;
    return k.getX() + (float) whiteIndex (note) * w - w * 0.3f;
}

float KeyboardView::noteRight (int note) const
{
    const auto k = keysArea();
    const float w = k.getWidth() / 36.0f;
    if (note >= highestNote) return k.getRight();
    if (isWhite (note)) return k.getX() + (float) (whiteIndex (note) + 1) * w;
    return k.getX() + (float) whiteIndex (note) * w + w * 0.3f;
}

int KeyboardView::noteNear (float x) const
{
    int best = lowestNote;
    float distance = 1.0e9f;
    for (int n = lowestNote; n <= highestNote; ++n)
    {
        const float centre = 0.5f * (noteLeft (n) + noteRight (n));
        if (std::abs (centre - x) < distance) { distance = std::abs (centre - x); best = n; }
    }
    return best;
}

int KeyboardView::zoneAt (juce::Point<float> p, int& part) const
{
    for (size_t row = 0; row < zones.size(); ++row)
    {
        const auto bar = barArea (row);
        if (p.y < bar.getY() - 1.0f || p.y > bar.getBottom() + 1.0f) continue;
        if (std::abs (p.x - bar.getX()) <= 12.0f) { part = 0; return (int) row; }
        if (std::abs (p.x - bar.getRight()) <= 12.0f) { part = 2; return (int) row; }
        if (bar.contains (p)) { part = 1; return (int) row; }
    }
    return -1;
}

void KeyboardView::paint (juce::Graphics& g)
{
    auto k = keysArea();
    const float w = k.getWidth() / 36.0f;

    // Keys first, then the range of the channel being dragged is shaded on them.
    for (int i = 0; i < 36; ++i)
    {
        auto key = juce::Rectangle<float> (k.getX() + (float) i * w, k.getY(), w - 1.5f, k.getHeight());
        g.setColour (juce::Colour (0xffececec));
        g.fillRoundedRectangle (key, 3.0f);
        g.fillRect (key.withHeight (5.0f));
        if (i % 7 == 0)
        {
            g.setColour (juce::Colour (0xff3a3a3a));
            g.setFont (GK::font (9.5f, true));
            g.drawText ("C" + juce::String (2 + i / 7), key.reduced (2.0f, 4.0f), juce::Justification::centredBottom);
        }
    }
    if (dragZone >= 0)
    {
        const auto& z = zones[(size_t) dragZone];
        const float left = noteLeft (juce::jmax (z.low, lowestNote)), right = noteRight (juce::jmin (z.high, highestNote));
        g.setColour (GK::strips[z.layer].withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (left, k.getY(), right - left, k.getHeight()));
    }
    g.setColour (GK::ground);
    for (int n = lowestNote; n <= highestNote; ++n)
        if (! isWhite (n))
            g.fillRoundedRectangle (noteLeft (n), k.getY(), noteRight (n) - noteLeft (n), k.getHeight() * 0.6f, 2.5f);

    for (size_t row = 0; row < zones.size(); ++row)
    {
        const auto& z = zones[row];
        const auto bar = barArea (row);
        const auto colour = GK::strips[z.layer];
        g.setColour (colour.withAlpha (dragZone >= 0 && dragZone != (int) row ? 0.55f : 1.0f));
        g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);
        // End handles.
        for (float x : { bar.getX() + bar.getHeight() * 0.5f, bar.getRight() - bar.getHeight() * 0.5f })
        {
            const float radius = bar.getHeight() * 0.32f;
            g.setColour (juce::Colour (0xff1a1a1a));
            g.fillEllipse (x - radius, bar.getCentreY() - radius, radius * 2.0f, radius * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawEllipse (x - radius, bar.getCentreY() - radius, radius * 2.0f, radius * 2.0f, 1.6f);
        }
        // Range and sound name in the middle.
        const float fontSize = juce::jmin (12.0f, bar.getHeight() * 0.58f);
        g.setFont (GK::font (fontSize, true));
        const auto lowText = gk::midiName (z.low), highText = gk::midiName (z.high);
        const auto chipWidth = [&] (const juce::String& t) { return juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 10.0f; };
        const float nameWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), z.name);
        const float inner = bar.getWidth() - bar.getHeight() * 2.2f;
        const bool showName = inner > chipWidth (lowText) + chipWidth (highText) + nameWidth + 16.0f;
        const float total = chipWidth (lowText) + chipWidth (highText) + 8.0f + (showName ? nameWidth + 16.0f : 0.0f);
        if (inner < chipWidth (lowText) + chipWidth (highText) + 8.0f) continue;
        float x = bar.getCentreX() - total * 0.5f;
        auto chip = [&] (const juce::String& t)
        {
            const auto r = juce::Rectangle<float> (x, bar.getY() + 3.0f, chipWidth (t), bar.getHeight() - 6.0f);
            g.setColour (juce::Colour (0xff1c1c1c));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::white);
            g.drawText (t, r, juce::Justification::centred, false);
            x += r.getWidth();
        };
        chip (lowText);
        x += showName ? 8.0f : 8.0f;
        if (showName)
        {
            g.setColour (juce::Colour (0xff121212));
            g.drawText (z.name, juce::Rectangle<float> (x, bar.getY(), nameWidth, bar.getHeight()), juce::Justification::centred, false);
            x += nameWidth + 8.0f;
        }
        chip (highText);
    }
}

int KeyboardView::noteAt (juce::Point<float> p) const
{
    auto k = keysArea();
    if (! k.contains (p)) return -1;
    if (p.y < k.getY() + k.getHeight() * 0.6f)
        for (int n = lowestNote; n <= highestNote; ++n)
            if (! isWhite (n) && p.x >= noteLeft (n) && p.x <= noteRight (n)) return n;
    for (int n = lowestNote; n <= highestNote; ++n)
        if (isWhite (n) && p.x >= noteLeft (n) && p.x < noteRight (n)) return n;
    return -1;
}

void KeyboardView::mouseMove (const juce::MouseEvent& e)
{
    int part = 1;
    const int zone = zoneAt (e.position, part);
    setMouseCursor (zone < 0 ? juce::MouseCursor::NormalCursor
                             : part == 1 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void KeyboardView::mouseDown (const juce::MouseEvent& e)
{
    dragZone = zoneAt (e.position, dragPart);
    if (dragZone >= 0)
    {
        const auto& z = zones[(size_t) dragZone];
        dragStartNote = noteNear (e.position.x);
        startLow = z.low;
        startHigh = z.high;
        repaint();
        return;
    }
    const int note = noteAt (e.position);
    if (note >= 0 && onNote) onNote (note);
}

void KeyboardView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragZone < 0) return;
    auto& z = zones[(size_t) dragZone];
    const int note = noteNear (e.position.x);
    int low = z.low, high = z.high;
    if (dragPart == 0) low = juce::jmin (note, high);
    else if (dragPart == 2) high = juce::jmax (note, low);
    else
    {
        // Moving the whole range keeps its width.
        const int width = startHigh - startLow;
        const int shift = note - dragStartNote;
        low = juce::jlimit (0, 127 - width, startLow + shift);
        high = low + width;
    }
    // An end dragged to the edge of the keyboard covers everything past it.
    if (dragPart == 0 && low <= lowestNote) low = 0;
    if (dragPart == 2 && high >= highestNote) high = 127;
    if (low != z.low || high != z.high)
    {
        z.low = low;
        z.high = high;
        repaint();
        if (onZone) onZone (z.layer, low, high);
    }
}

void KeyboardView::mouseUp (const juce::MouseEvent&)
{
    dragZone = -1;
    repaint();
}

void KeyboardView::mouseDoubleClick (const juce::MouseEvent& e)
{
    int part = 1;
    const int zone = zoneAt (e.position, part);
    if (zone < 0) return;
    auto& z = zones[(size_t) zone];
    z.low = 0;
    z.high = 127;
    repaint();
    if (onZone) onZone (z.layer, 0, 127);
}

void ParamKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto knob = b.removeFromTop (b.getHeight() - 34.0f).reduced (6.0f);
    const float size = juce::jmin (knob.getWidth(), knob.getHeight());
    knob = knob.withSizeKeepingCentre (size, size);
    const auto centre = knob.getCentre();
    const float radius = size * 0.5f - 3.0f;
    const float startAngle = juce::MathConstants<float>::pi * 1.25f;
    const float endAngle = juce::MathConstants<float>::pi * 2.75f;
    const float valueAngle = startAngle + (endAngle - startAngle) * (float) juce::jlimit (0.0, 1.0, value);
    juce::Path track, fill;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    fill.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, valueAngle, true);
    juce::PathStrokeType stroke (size * 0.09f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (juce::Colour (0xff343434));
    g.strokePath (track, stroke);
    g.setColour (colour);
    g.strokePath (fill, stroke);
    const float inner = radius - size * 0.16f;
    g.setColour (juce::Colour (0xff1f1f1f));
    g.fillEllipse (centre.x - inner, centre.y - inner, inner * 2.0f, inner * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.drawLine (juce::Line<float> (centre.getPointOnCircumference (inner * 0.3f, valueAngle),
                                   centre.getPointOnCircumference (inner - 1.0f, valueAngle)), 2.0f);
    GK::label (g, name.toUpperCase(), b.removeFromTop (16.0f).toNearestInt(), juce::Justification::centred);
    g.setColour (turning ? colour : GK::text);
    g.setFont (GK::mono (12.0f, true));
    g.drawText (text ? text (value) : juce::String (juce::roundToInt (value * 100.0)) + "%", b, juce::Justification::centred);
}

void ParamKnob::mouseDrag (const juce::MouseEvent& e)
{
    set (std::round (juce::jlimit (0.0, 1.0, start - e.getDistanceFromDragStartY() / 160.0) * 100.0) / 100.0);
}

void ParamKnob::set (double v)
{
    if (std::abs (v - value) < 0.001) return;
    value = v;
    repaint();
    if (onChange) onChange (v);
}

void FxPadButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool empty = name.isEmpty();
    g.setColour (playing ? GK::accent : empty ? GK::well : juce::Colour (0xff333333));
    g.fillRoundedRectangle (r, 6.0f);
    if (down && ! playing)
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    const auto ink = playing ? GK::onAccent : GK::text;
    g.setColour (playing ? GK::onAccent : GK::muted);
    g.setFont (GK::mono (9.0f));
    g.drawText (juce::String (number), r.reduced (5.0f, 3.0f), juce::Justification::topLeft);
    if (empty)
    {
        g.setColour (GK::muted);
        g.setFont (GK::font (18.0f, true));
        g.drawText ("+", r, juce::Justification::centred);
        return;
    }
    auto text = r.reduced (6.0f, 10.0f);
    if (loops) text.removeFromBottom (8.0f);
    g.setColour (ink);
    g.setFont (GK::font (12.0f, true));
    g.drawFittedText (name, text.toNearestInt(), juce::Justification::centred, 2, 0.75f);
    if (loops)
    {
        // A small loop arrow.
        const auto c = juce::Point<float> (r.getCentreX(), r.getBottom() - 9.0f);
        juce::Path arrow;
        arrow.addCentredArc (c.x, c.y, 6.0f, 3.5f, 0.0f, 0.3f, juce::MathConstants<float>::twoPi - 0.3f, true);
        g.setColour (playing ? GK::onAccent : GK::muted);
        g.strokePath (arrow, juce::PathStrokeType (1.4f));
    }
}

void FxPadButton::mouseDown (const juce::MouseEvent& e)
{
    down = true;
    menuShown = false;
    pressedAt = juce::Time::getMillisecondCounter();
    repaint();
    if (e.mods.isPopupMenu())
    {
        menuShown = true;
        if (onMenu) onMenu();
        return;
    }
    // A long press (touch screens) opens the menu.
    juce::Component::SafePointer<FxPadButton> safe (this);
    const auto pressed = pressedAt;
    juce::Timer::callAfterDelay (600, [safe, pressed]
    {
        if (safe != nullptr && safe->down && ! safe->menuShown && safe->pressedAt == pressed)
        {
            safe->menuShown = true;
            if (safe->onMenu) safe->onMenu();
        }
    });
}

void FxPadButton::mouseUp (const juce::MouseEvent& e)
{
    down = false;
    repaint();
    if (! menuShown && contains (e.getPosition()) && onTap) onTap();
}
