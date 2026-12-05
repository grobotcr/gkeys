import SwiftUI

/// The four effect slots of a channel: one MIDI effect and three audio effects.
struct EffectSlots: View {
    @EnvironmentObject private var model: PerformanceModel
    let index: Int
    let layer: Layer
    let color: Color

    var body: some View {
        VStack(spacing: 5) {
            MIDIEffectButton(index: index, slot: layer.midiFx, color: color)
            ForEach(0..<3, id: \.self) { slot in
                AudioEffectButton(index: index, number: slot, slot: layer.fx[slot], color: color)
            }
        }
        .padding(.horizontal, 6).padding(.top, 8)
    }
}

private struct SlotFace: View {
    let caption: String
    let name: String
    let empty: Bool
    let on: Bool
    let color: Color
    var amount: Binding<Double>? = nil
    var defaultAmount: Double = 0.35
    var valueText: (Double) -> String = { "\(Int(($0 * 100).rounded()))%" }
    let toggle: () -> Void
    let open: () -> Void
    @State private var turning = false

    var body: some View {
        HStack(spacing: 0) {
            Button(action: toggle) {
                Image(systemName: "power").font(.system(size: 13, weight: .bold))
                    .foregroundStyle(on && !empty ? Color(white: 0.07) : GK.muted)
                    .frame(width: 26, height: 38)
                    .background(on && !empty ? color : GK.well)
            }
            .buttonStyle(.plain)
            .disabled(empty)
            .accessibilityLabel(on ? "Apagar \(name)" : "Encender \(name)")
            Button(action: open) {
                VStack(alignment: .leading, spacing: 0) {
                    Text(turning ? valueText(amount?.wrappedValue ?? 0) : caption)
                        .font(GK.font(9, .medium)).foregroundStyle(turning ? color : GK.muted)
                    Text(name).font(GK.font(12, .semibold)).lineLimit(1).minimumScaleFactor(0.7)
                        .foregroundStyle(empty ? GK.muted : GK.text)
                }
                .padding(.leading, 5)
                .frame(maxWidth: .infinity, minHeight: 38, alignment: .leading)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            if let amount, !empty {
                Knob(value: amount, defaultValue: defaultAmount, color: on ? color : GK.muted, turning: $turning)
                    .frame(width: 32, height: 38)
            }
        }
        .background(GK.raised)
        .clipShape(RoundedRectangle(cornerRadius: 5))
        .overlay(RoundedRectangle(cornerRadius: 5).stroke(Color.black.opacity(0.5)))
    }
}

private extension PerformanceModel {
    func editLayer(_ index: Int, _ change: (inout Layer) -> Void) {
        guard var song = current else { return }
        var layer = song.layers[index]
        change(&layer)
        song.setLayer(layer, at: index)
        update(song)
    }
}

struct MIDIEffectButton: View {
    @EnvironmentObject private var model: PerformanceModel
    let index: Int
    let slot: MIDIEffectSlot
    let color: Color
    @State private var open = false

    var body: some View {
        SlotFace(caption: slot.type == .arpeggiator ? "MIDI · \(MIDIEffectSlot.rateNames[slot.rateIndex])" : "MIDI",
                 name: slot.type.label, empty: slot.type == .none, on: slot.isOn, color: color,
                 toggle: { model.editLayer(index) { $0.midiEffect?.isOn = !slot.isOn; if $0.midiEffect == nil { $0.midiEffect = MIDIEffectSlot(type: slot.type, isOn: !slot.isOn) } } },
                 open: { open = true })
        .popover(isPresented: $open) {
            VStack(alignment: .leading, spacing: 6) {
                GK.label("EFECTO MIDI · \(Song.stripNames[index])")
                ForEach(MIDIEffectType.allCases) { type in
                    Button {
                        model.editLayer(index) { $0.midiEffect = MIDIEffectSlot(type: type, isOn: true, rate: slot.rate) }
                        if type != .arpeggiator { open = false }
                    } label: {
                        EffectChoice(title: type.label, detail: detail(type), selected: type == slot.type)
                    }.buttonStyle(.plain)
                }
                if slot.type == .arpeggiator {
                    GK.label("VELOCIDAD").padding(.top, 8)
                    HStack(spacing: 6) {
                        ForEach(0..<4, id: \.self) { rate in
                            Button {
                                model.editLayer(index) { $0.midiEffect = MIDIEffectSlot(type: .arpeggiator, isOn: true, rate: rate) }
                            } label: {
                                Text(MIDIEffectSlot.rateNames[rate]).font(GK.font(14, .bold))
                                    .foregroundStyle(rate == slot.rateIndex ? GK.onAccent : GK.text)
                                    .frame(maxWidth: .infinity).frame(height: 40)
                                    .background(rate == slot.rateIndex ? GK.accent : GK.raised, in: RoundedRectangle(cornerRadius: 6))
                            }.buttonStyle(.plain)
                        }
                    }
                }
            }
            .padding(16).frame(width: 300).background(GK.panel)
            .presentationCompactAdaptation(.popover)
        }
    }

    private func detail(_ type: MIDIEffectType) -> String {
        switch type {
        case .none: "Sin efecto"
        case .octaveUp: "Suma la misma nota una octava arriba"
        case .octaveDown: "Suma la misma nota una octava abajo"
        case .easyChord: "Una tecla toca el acorde del tono de la canción"
        case .arpeggiator: "Arpegia las notas que mantienes, al tempo"
        }
    }
}

struct AudioEffectButton: View {
    @EnvironmentObject private var model: PerformanceModel
    let index: Int
    let number: Int
    let slot: EffectSlot
    let color: Color
    @State private var open = false

    var body: some View {
        SlotFace(caption: slot.type == .hall || slot.type == .space ? "Reverb" : "FX \(number + 1)",
                 name: slot.type.shortLabel, empty: slot.type == .none,
                 on: slot.isOn, color: color,
                 amount: main.map { p in Binding(get: { slot.value(p.field) }, set: { value in change { $0.set(p.field, value) } }) },
                 defaultAmount: main.map { EffectSlot.defaults(slot.type).value($0.field) } ?? 0.35,
                 valueText: { value in main?.text(value) ?? "" },
                 toggle: { change { $0.isOn.toggle() } },
                 open: { open = true })
        .popover(isPresented: $open) {
            VStack(alignment: .leading, spacing: 6) {
                GK.label("AUDIO 0\(number + 1) · \(Song.stripNames[index])")
                if !slot.type.parameters.isEmpty {
                    HStack(alignment: .top, spacing: 14) {
                        ForEach(slot.type.parameters) { p in
                            ParameterKnob(name: p.name, text: p.text(slot.value(p.field)),
                                          value: Binding(get: { slot.value(p.field) }, set: { value in change { $0.set(p.field, value) } }),
                                          defaultValue: EffectSlot.defaults(slot.type).value(p.field),
                                          color: color)
                        }
                    }
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 10)
                    .background(GK.ground, in: RoundedRectangle(cornerRadius: 8))
                    if slot.type == .delay {
                        Text("El tiempo sigue el tempo de la canción (\(model.current?.bpm ?? 72) BPM).")
                            .font(GK.font(12)).foregroundStyle(GK.muted)
                    }
                }
                LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 4) {
                    ForEach(EffectType.allCases) { type in
                        Button {
                            change { if $0.type != type { $0 = EffectSlot.defaults(type) } }
                        } label: {
                            EffectChoice(title: type.label, detail: nil, selected: type == slot.type)
                        }.buttonStyle(.plain)
                    }
                }
            }
            .padding(16).frame(width: 360).background(GK.panel)
            .presentationCompactAdaptation(.popover)
        }
    }

    private var main: EffectParameter? { slot.type.parameters.first }

    private func change(_ edit: (inout EffectSlot) -> Void) {
        model.editLayer(index) { layer in
            var slots = layer.fx
            edit(&slots[number])
            layer.effects = slots
        }
    }
}

private struct EffectChoice: View {
    let title: String
    let detail: String?
    let selected: Bool
    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 1) {
                Text(title).font(GK.font(15, .semibold))
                if let detail { Text(detail).font(GK.font(11)).foregroundStyle(GK.muted) }
            }
            Spacer()
            if selected { Image(systemName: "checkmark").font(.system(size: 13, weight: .bold)).foregroundStyle(GK.accent) }
        }
        .padding(.horizontal, 10).frame(minHeight: 38)
        .background(selected ? GK.raised : Color.clear, in: RoundedRectangle(cornerRadius: 5))
        .contentShape(Rectangle())
    }
}

/// Song tempo, used by the delay and the arpeggiator.
struct TempoControl: View {
    @EnvironmentObject private var model: PerformanceModel
    @State private var open = false
    @State private var taps: [Date] = []

    var body: some View {
        Button { open = true } label: {
            VStack(spacing: 0) {
                GK.label("TEMPO")
                Text("\(model.current?.bpm ?? 72)").font(GK.font(22, .bold))
            }
            .frame(width: 72, height: 52)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Tempo \(model.current?.bpm ?? 72) BPM")
        .popover(isPresented: $open) {
            VStack(spacing: 12) {
                GK.label("TEMPO DE LA CANCIÓN")
                Text("\(model.current?.bpm ?? 72) BPM").font(GK.font(30, .bold))
                HStack(spacing: 6) {
                    ForEach([-5, -1, 1, 5], id: \.self) { step in
                        Button { set((model.current?.bpm ?? 72) + step) } label: {
                            Text(step > 0 ? "+\(step)" : "\(step)").font(GK.font(16, .bold))
                                .frame(width: 58, height: 44)
                                .background(GK.raised, in: RoundedRectangle(cornerRadius: 6))
                        }.buttonStyle(.plain)
                    }
                }
                Button { tap() } label: {
                    Text("TAP · toca al ritmo").font(GK.font(15, .bold))
                        .frame(maxWidth: .infinity).frame(height: 52)
                        .foregroundStyle(GK.onAccent)
                        .background(GK.accent, in: RoundedRectangle(cornerRadius: 6))
                }.buttonStyle(.plain)
            }
            .padding(18).frame(width: 280).background(GK.panel)
            .presentationCompactAdaptation(.popover)
        }
    }

    private func set(_ bpm: Int) {
        guard var song = model.current else { return }
        song.tempo = max(40, min(220, bpm))
        model.update(song)
    }

    private func tap() {
        let now = Date()
        taps = Array((taps + [now]).filter { now.timeIntervalSince($0) < 3 }.suffix(5))
        guard taps.count >= 2 else { return }
        let gaps = zip(taps.dropFirst(), taps).map { $0.0.timeIntervalSince($0.1) }
        let average = gaps.reduce(0, +) / Double(gaps.count)
        if average > 0 { set(Int((60 / average).rounded())) }
    }
}

/// A small rotary knob in the style of a hardware mixer: drag up or down to turn
/// it, double-tap to go back to the effect's usual amount.
struct Knob: View {
    @Binding var value: Double
    let defaultValue: Double
    let color: Color
    @Binding var turning: Bool
    var size: CGFloat = 24
    @State private var start: Double?

    private let sweep = 0.75 // three quarters of a turn

    var body: some View {
        ZStack {
            let line = size * 0.15
            Circle().trim(from: 0, to: sweep)
                .stroke(Color(white: 0.2), style: StrokeStyle(lineWidth: line, lineCap: .round))
                .rotationEffect(.degrees(135))
            Circle().trim(from: 0, to: sweep * max(0, min(1, value)))
                .stroke(color, style: StrokeStyle(lineWidth: line, lineCap: .round))
                .rotationEffect(.degrees(135))
            Circle().fill(Color(white: 0.13)).padding(size * 0.25)
            Capsule().fill(Color.white.opacity(0.9))
                .frame(width: max(2, size * 0.08), height: size * 0.3)
                .offset(y: -size * 0.25)
                .rotationEffect(.degrees(-135 + 270 * max(0, min(1, value))))
        }
        .frame(width: size, height: size)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .contentShape(Rectangle())
        .gesture(
            DragGesture(minimumDistance: 0)
                .onChanged { drag in
                    if start == nil { start = value; turning = true }
                    let delta = Double(-drag.translation.height) / 160
                    let next = max(0, min(1, (start ?? value) + delta))
                    if abs(next - value) >= 0.005 { value = (next * 100).rounded() / 100 }
                }
                .onEnded { _ in start = nil; turning = false }
        )
        .simultaneousGesture(TapGesture(count: 2).onEnded { value = defaultValue })
        .accessibilityElement()
        .accessibilityLabel("Cantidad del efecto")
        .accessibilityValue("\(Int(value * 100)) por ciento")
        .accessibilityAdjustableAction { direction in
            value = max(0, min(1, value + (direction == .increment ? 0.05 : -0.05)))
        }
    }
}

/// A larger knob with its name and value, for the effect panel.
struct ParameterKnob: View {
    let name: String
    let text: String
    @Binding var value: Double
    let defaultValue: Double
    let color: Color
    @State private var turning = false

    var body: some View {
        VStack(spacing: 4) {
            Knob(value: $value, defaultValue: defaultValue, color: color, turning: $turning, size: 50)
                .frame(width: 64, height: 60)
            Text(name.uppercased()).font(GK.font(10, .bold)).foregroundStyle(GK.muted)
            Text(text).font(GK.mono(12, .bold)).foregroundStyle(turning ? color : GK.text)
        }
        .frame(width: 92)
    }
}
