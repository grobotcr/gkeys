import SwiftUI

/// The channel's name at the top of its strip. Tapping it opens the channel's
/// options: Mono, Sin pedal, touch sensitivity and the volume envelope (AHDSR).
struct ChannelHeader: View {
    @EnvironmentObject private var model: PerformanceModel
    let index: Int
    let layer: Layer
    let color: Color
    let editSong: () -> Void
    @State private var open = false

    var body: some View {
        Button { open = true } label: {
            HStack(spacing: 4) {
                Text(Song.stripNames[index]).font(GK.font(13, .bold)).tracking(0.5)
                    .lineLimit(1).minimumScaleFactor(0.7)
                Spacer(minLength: 2)
                if layer.env.isOn { tag("ENV") }
                if layer.isMono { tag("MONO") }
            }
            .foregroundStyle(Color(white: 0.07))
            .padding(.horizontal, 8).frame(maxWidth: .infinity, alignment: .leading)
            .frame(height: 30).background(color)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Opciones del canal \(Song.stripNames[index])")
        .popover(isPresented: $open) {
            ChannelOptions(index: index, color: color, editSong: { open = false; editSong() })
                .environmentObject(model)
                .presentationCompactAdaptation(.popover)
        }
    }

    private func tag(_ text: String) -> some View {
        Text(text).font(GK.font(8, .bold)).padding(.horizontal, 3).padding(.vertical, 1)
            .overlay(RoundedRectangle(cornerRadius: 2).stroke(Color(white: 0.07), lineWidth: 1))
    }
}

struct ChannelOptions: View {
    @EnvironmentObject private var model: PerformanceModel
    let index: Int
    let color: Color
    let editSong: () -> Void

    private var layer: Layer { model.current?.layers[index] ?? Layer(instrument: .piano, volume: 0) }

    private func change(_ edit: (inout Layer) -> Void) {
        guard var song = model.current else { return }
        var l = song.layers[index]
        edit(&l)
        song.setLayer(l, at: index)
        model.update(song)
    }

    private func envKnob(_ name: String, _ key: WritableKeyPath<ChannelEnvelope, Double>, _ fallback: Double,
                         _ text: @escaping (Double) -> String) -> some View {
        ParameterKnob(name: name, text: text(layer.env[keyPath: key]),
                      value: Binding(get: { layer.env[keyPath: key] },
                                     set: { v in change { l in var e = l.env; e[keyPath: key] = v; l.envelope = e } }),
                      defaultValue: fallback, color: color)
    }

    private static func time(_ s: Double) -> String { s < 1 ? "\(Int((s * 1000).rounded())) ms" : String(format: "%.2f s", s) }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            GK.label("OPCIONES DEL CANAL · \(Song.stripNames[index])")
            HStack(alignment: .center, spacing: 16) {
                VStack(spacing: 8) {
                    toggle("Mono", layer.isMono) { $0.mono = !$0.isMono }
                    toggle("Sin pedal", layer.ignoresPedal) { $0.noPedal = !$0.ignoresPedal }
                }
                .frame(width: 130)
                ParameterKnob(name: "Sensibilidad",
                              text: layer.touchSense < 0.01 ? "Fija" : "\(Int((layer.touchSense * 100).rounded()))%",
                              value: Binding(get: { layer.touchSense }, set: { v in change { $0.touch = v } }),
                              defaultValue: 1, color: color)
                Spacer()
            }
            .padding(12)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 8))

            VStack(alignment: .leading, spacing: 8) {
                HStack {
                    GK.label("ENVOLVENTE (AHDSR)")
                    Spacer()
                    toggle("Activa", layer.env.isOn) { l in var e = l.env; e.isOn.toggle(); l.envelope = e }
                        .frame(width: 120)
                }
                HStack(spacing: 0) {
                    envKnob("Ataque", \.attack, 0) { Self.time(ChannelEnvelope.seconds($0, 0.002, 4)) }
                    envKnob("Hold", \.hold, 0) { String(format: "%.2f s", $0 * 2) }
                    envKnob("Decay", \.decay, 0.5) { Self.time(ChannelEnvelope.seconds($0, 0.01, 4)) }
                    envKnob("Sustain", \.sustain, 1) { "\(Int(($0 * 100).rounded()))%" }
                    envKnob("Release", \.release, 0.55) { Self.time(ChannelEnvelope.seconds($0, 0.02, 6)) }
                }
                .opacity(layer.env.isOn ? 1 : 0.55)
            }
            .padding(12)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 8))

            Button(action: editSong) {
                Text("Editar canción…").font(GK.font(14, .semibold))
                    .frame(maxWidth: .infinity).frame(height: 40)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 6))
            }.buttonStyle(.plain)
        }
        .padding(16)
        .frame(width: 520)
        .background(GK.panel)
    }

    private func toggle(_ title: String, _ on: Bool, _ flip: @escaping (inout Layer) -> Void) -> some View {
        Button { change(flip) } label: {
            Text(title).font(GK.font(14, .semibold))
                .foregroundStyle(on ? Color(white: 0.07) : GK.text)
                .frame(maxWidth: .infinity).frame(height: 40)
                .background(on ? color : GK.raised, in: RoundedRectangle(cornerRadius: 6))
        }.buttonStyle(.plain)
    }
}
