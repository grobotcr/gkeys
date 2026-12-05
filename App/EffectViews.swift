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
                    Text(turning ? "\(Int((amount?.wrappedValue ?? 0) * 100))%" : caption)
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
        SlotFace(caption: "MIDI", name: slot.type.label, empty: slot.type == .none, on: slot.isOn, color: color,
                 toggle: { model.editLayer(index) { $0.midiEffect = MIDIEffectSlot(type: slot.type, isOn: !slot.isOn) } },
                 open: { open = true })
        .popover(isPresented: $open) {
            VStack(alignment: .leading, spacing: 6) {
                GK.label("EFECTO MIDI · \(Song.stripNames[index])")
                ForEach(MIDIEffectType.allCases) { type in
                    Button {
                        model.editLayer(index) { $0.midiEffect = MIDIEffectSlot(type: type, isOn: true) }
                        open = false
                    } label: {
                        EffectChoice(title: type.label, detail: detail(type), selected: type == slot.type)
                    }.buttonStyle(.plain)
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
                 amount: Binding(get: { slot.mix }, set: { value in change { $0.mix = value } }),
                 defaultAmount: slot.type.defaultMix,
                 toggle: { change { $0.isOn.toggle() } },
                 open: { open = true })
        .popover(isPresented: $open) {
            VStack(alignment: .leading, spacing: 6) {
                GK.label("AUDIO 0\(number + 1) · \(Song.stripNames[index])")
                ForEach(EffectType.allCases) { type in
                    Button {
                        change { if $0.type != type { $0 = EffectSlot(type: type, isOn: true, mix: type.defaultMix) } }
                    } label: {
                        EffectChoice(title: type.label, detail: nil, selected: type == slot.type)
                    }.buttonStyle(.plain)
                }
                if slot.type != .none {
                    HStack(spacing: 10) {
                        GK.label("MEZCLA")
                        HFader(value: Binding(get: { slot.mix }, set: { value in change { $0.mix = value } }),
                               range: 0...1, fill: color)
                        Text("\(Int(slot.mix * 100))%").font(GK.mono(13)).frame(width: 40, alignment: .trailing)
                    }
                    .padding(.top, 8)
                    if slot.type == .delay {
                        Text("Corchea con puntillo al tempo de la canción (\(model.current?.bpm ?? 72) BPM).")
                            .font(GK.font(12)).foregroundStyle(GK.muted)
                    }
                }
            }
            .padding(16).frame(width: 300).background(GK.panel)
            .presentationCompactAdaptation(.popover)
        }
    }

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
    @State private var start: Double?

    private let sweep = 0.75 // three quarters of a turn

    var body: some View {
        ZStack {
            Circle().trim(from: 0, to: sweep)
                .stroke(Color(white: 0.2), style: StrokeStyle(lineWidth: 3.5, lineCap: .round))
                .rotationEffect(.degrees(135))
            Circle().trim(from: 0, to: sweep * max(0, min(1, value)))
                .stroke(color, style: StrokeStyle(lineWidth: 3.5, lineCap: .round))
                .rotationEffect(.degrees(135))
            Circle().fill(Color(white: 0.13)).padding(6)
            Capsule().fill(Color.white.opacity(0.9))
                .frame(width: 2, height: 7)
                .offset(y: -6)
                .rotationEffect(.degrees(-135 + 270 * max(0, min(1, value))))
        }
        .frame(width: 24, height: 24)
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
