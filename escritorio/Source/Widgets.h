#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "Model.h"

namespace GK
{
const juce::Colour ground   { 0xff161616 };
const juce::Colour bar      { 0xff262626 };
const juce::Colour panel    { 0xff232323 };
const juce::Colour strip    { 0xff2a2a2a };
const juce::Colour well     { 0xff1a1a1a };
const juce::Colour raised   { 0xff363636 };
const juce::Colour track    { 0xff3a3a3a };
const juce::Colour line     { 0xff101010 };
const juce::Colour text     { 0xffe6e6e6 };
const juce::Colour muted    { 0xff9a9a9a };
const juce::Colour cap      { 0xfff2f2f2 };
const juce::Colour accent   { 0xff3fc7b5 };
const juce::Colour onAccent { 0xff0e1a1c };
const juce::Colour panic    { 0xffe5484d };
const juce::Colour ok       { 0xff4bd865 };
const juce::Colour warn     { 0xffe8a23a };
extern const juce::Colour strips[8];

juce::Font font (float size, bool bold = false);
juce::Font mono (float size, bool bold = false);
void label (juce::Graphics&, const juce::String&, juce::Rectangle<int>,
            juce::Justification = juce::Justification::centredLeft);
void panelBox (juce::Graphics&, juce::Rectangle<int>);
} // namespace GK

/// Flat dark button with optional custom decoration.
class FlatButton : public juce::Button
{
public:
    explicit FlatButton (const juce::String& text = {}) : juce::Button (text) {}
    juce::Colour fill = GK::raised, ink = GK::text;
    float fontSize = 14.0f, radius = 6.0f;
    bool bold = true, outline = true;
    juce::Justification justification = juce::Justification::centred;
    std::function<void (juce::Graphics&, juce::Rectangle<float>)> decorate;
    int textInset = 6;

protected:
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/// Touch-friendly fader: vertical (channel) or horizontal (master, effects).
class Fader : public juce::Component
{
public:
    explicit Fader (bool isVertical) : vertical (isVertical) {}
    void setRange (double lo, double hi) { minValue = lo; maxValue = hi; }
    void setValue (double v) { value = juce::jlimit (minValue, maxValue, v); repaint(); }
    double getValue() const { return value; }
    juce::Colour fill = GK::text;
    std::function<void (double)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { update (e); }
    void mouseDrag (const juce::MouseEvent& e) override { update (e); }

private:
    void update (const juce::MouseEvent&);
    bool vertical;
    double value = 0.0, minValue = 0.0, maxValue = 1.0;
};

/// One of the eight mixer channels.
class ChannelStrip : public juce::Component
{
public:
    explicit ChannelStrip (int index);
    void setLayer (const gk::Layer&, const juce::String& status);
    std::function<void()> onEdit;
    std::function<void()> onChooseSound;
    std::function<void (double)> onVolume;
    std::function<void()> onToggle;
    /// Effect slots: 0 is the MIDI effect, 1-3 the audio effects.
    std::function<void (int slot)> onToggleEffect;
    std::function<void (int slot, juce::Rectangle<int> screenArea)> onOpenEffect;
    std::function<void (int slot, double amount)> onEffectAmount;   // slots 1-3
    std::function<void (juce::Rectangle<int> screenArea)> onOptions;  // the channel's name
    juce::Rectangle<int> effectScreenArea (int slot) const { return localAreaToGlobal (effectAreas[(size_t) slot]); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    int index;
    gk::Layer layer;
    juce::String status;
    Fader fader { true };
    FlatButton toggle;
    juce::Rectangle<int> headerArea, soundArea, valueArea;
    std::array<juce::Rectangle<int>, 4> effectAreas;
    void paintEffect (juce::Graphics&, int slot);
    juce::Rectangle<int> knobArea (int slot) const;
    int turningSlot = -1;
    double turnStart = 0.0;
    bool turned = false;
public:
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
};

/// Setlist rows: number, title and key; right-click for more.
class SongList : public juce::Component
{
public:
    std::function<void (int row)> onSelect;
    std::function<void (int row)> onEdit, onDelete;
    std::function<void (int row, int delta)> onMove;
    void setSongs (const std::vector<gk::Song>& songs, const juce::String& selectedId);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int rowHeight = 56;

private:
    std::vector<gk::Song> items;
    juce::String selected;
};

/// Four-octave keyboard (C3–C7) with the active layer zones above it.
/// The keyboard (C2-C7, 61 keys) with one bar per channel in use. Drag a bar's
/// ends to change that channel's range, drag its middle to move it, double-click
/// it to cover the whole keyboard again.
class KeyboardView : public juce::Component
{
public:
    static constexpr int lowestNote = 36, highestNote = 96;
    std::function<void (int note)> onNote;
    std::function<void (int layer, int low, int high)> onZone;
    void setSong (const gk::Song* song);
    /// Height that fits the bars of every channel in use plus the keys.
    int preferredHeight() const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Zone { int layer, low, high; juce::String name; };
    juce::Rectangle<float> keysArea() const;
    juce::Rectangle<float> barArea (size_t row) const;
    float rowHeight() const;
    float noteLeft (int note) const;
    float noteRight (int note) const;
    int noteNear (float x) const;
    int noteAt (juce::Point<float>) const;
    int zoneAt (juce::Point<float>, int& part) const; // part: 0 low end, 1 middle, 2 high end
    std::vector<Zone> zones;
    int dragZone = -1, dragPart = 1, dragStartNote = 0, startLow = 0, startHigh = 0;
};

/// A rotary knob with its name and value, for the effect panel. Drag up or down;
/// double-click goes back to the default.
class ParamKnob : public juce::Component
{
public:
    juce::String name;
    juce::Colour colour = GK::accent;
    double value = 0.5, defaultValue = 0.5;
    std::function<juce::String (double)> text;
    std::function<void (double)> onChange;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { start = value; turning = true; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent&) override { turning = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { set (defaultValue); }

private:
    void set (double v);
    double start = 0.0;
    bool turning = false;
};

/// One sound-effect pad. Tap plays it; right-click or a long press opens its menu.
class FxPadButton : public juce::Component
{
public:
    int number = 1;
    juce::String name;      // empty: no sound yet
    bool loops = false, playing = false;
    std::function<void()> onTap, onMenu;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    bool menuShown = false, down = false;
    juce::uint32 pressedAt = 0;
};
