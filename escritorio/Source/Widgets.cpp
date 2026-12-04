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
        area = r.removeFromTop (38).reduced (6, 0);
        r.removeFromTop (4);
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
    }
    else
    {
        const auto& e = layer.effects[(size_t) slot - 1];
        empty = e.type == gk::fxNone;
        on = e.on;
        caption = "Audio 0" + juce::String (slot);
        name = gk::effectLabel (e.type);
    }
    const bool lit = on && ! empty;
    auto r = area.toFloat();
    juce::Path shape;
    shape.addRoundedRectangle (r, 5.0f);
    g.saveState();
    g.reduceClipRegion (shape);
    g.setColour (GK::raised);
    g.fillRect (r);
    auto power = r.removeFromLeft (30.0f);
    g.setColour (lit ? GK::strips[index] : GK::well);
    g.fillRect (power);
    g.restoreState();
    // Power symbol.
    const auto c = power.getCentre();
    juce::Path symbol;
    symbol.addCentredArc (c.x, c.y + 1.0f, 6.0f, 6.0f, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
    symbol.startNewSubPath (c.x, c.y - 6.0f);
    symbol.lineTo (c.x, c.y);
    g.setColour (lit ? juce::Colour (0xff121212) : GK::muted);
    g.strokePath (symbol, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    auto text = r.reduced (6.0f, 3.0f);
    g.setColour (GK::muted);
    g.setFont (GK::font (9.5f));
    g.drawText (caption, text.removeFromTop (12.0f), juce::Justification::centredLeft, true);
    g.setColour (empty ? GK::muted : GK::text);
    g.setFont (GK::font (12.5f, true));
    g.drawFittedText (name, text.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 5.0f, 1.0f);
}

void ChannelStrip::mouseUp (const juce::MouseEvent& e)
{
    if (headerArea.contains (e.getPosition()))
    {
        if (onEdit) onEdit();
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
            if (e.x < area.getX() + 30 && ! empty)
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
            if (l.volume > 0.0 && ! l.muted) zones.push_back ({ i, { l.lowKey, l.highKey } });
        }
    repaint();
}

juce::Rectangle<float> KeyboardView::keysArea() const
{
    return getLocalBounds().toFloat().withTrimmedTop ((float) juce::jmax (14, (int) zones.size() * 8) + 6.0f);
}

void KeyboardView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    float y = 0.0f;
    for (auto& z : zones)
    {
        const float start = juce::jlimit (0.0f, 1.0f, (float) (z.second.first - 48) / 48.0f);
        const float end = juce::jlimit (0.0f, 1.0f, (float) (z.second.second - 48) / 48.0f);
        g.setColour (GK::strips[z.first]);
        g.fillRoundedRectangle (b.getX() + b.getWidth() * start, y, juce::jmax (0.0f, b.getWidth() * (end - start)), 5.0f, 2.5f);
        y += 8.0f;
    }

    auto k = keysArea();
    const float w = (k.getWidth() + 2.0f) / 28.0f;
    for (int i = 0; i < 28; ++i)
    {
        auto key = juce::Rectangle<float> (k.getX() + (float) i * w, k.getY(), w - 2.0f, k.getHeight());
        g.setColour (juce::Colour (0xffececec));
        g.fillRoundedRectangle (key, 4.0f);
        g.fillRect (key.withHeight (6.0f));
        if (i % 7 == 0)
        {
            g.setColour (juce::Colour (0xff3a3a3a));
            g.setFont (GK::font (10.0f, true));
            g.drawText ("C" + juce::String (3 + i / 7), key.reduced (4.0f, 4.0f), juce::Justification::bottomLeft);
        }
    }
    g.setColour (GK::ground);
    for (int octave = 0; octave < 4; ++octave)
        for (int j = 0; j < 5; ++j)
        {
            const float x = k.getX() + (float) (octave * 7 + blackAfter[j] + 1) * w - w * 0.28f - 1.0f;
            g.fillRoundedRectangle (x, k.getY(), w * 0.56f, k.getHeight() * 0.6f, 3.0f);
        }
}

int KeyboardView::noteAt (juce::Point<float> p) const
{
    auto k = keysArea();
    if (! k.contains (p)) return -1;
    const float w = (k.getWidth() + 2.0f) / 28.0f;
    if (p.y < k.getY() + k.getHeight() * 0.6f)
        for (int octave = 0; octave < 4; ++octave)
            for (int j = 0; j < 5; ++j)
            {
                const float x = k.getX() + (float) (octave * 7 + blackAfter[j] + 1) * w - w * 0.28f - 1.0f;
                if (p.x >= x && p.x <= x + w * 0.56f) return 48 + octave * 12 + blackSteps[j];
            }
    const int i = juce::jlimit (0, 27, (int) ((p.x - k.getX()) / w));
    return 48 + (i / 7) * 12 + whiteSteps[i % 7];
}

void KeyboardView::mouseDown (const juce::MouseEvent& e)
{
    const int note = noteAt (e.position);
    if (note >= 0 && onNote) onNote (note);
}
