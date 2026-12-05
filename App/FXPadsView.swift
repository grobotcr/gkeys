import SwiftUI
import UniformTypeIdentifiers

/// The pad panel's second mode: twelve pads for claps, triangles, cymbal swells,
/// rain, sleigh bells… Tap to play; a looping pad keeps going until tapped again.
/// Long-press a pad for its options. Each pad can also be played from a physical
/// pad: Controles MIDI > Pads de efectos.
struct EffectPadsGrid: View {
    @EnvironmentObject private var model: PerformanceModel
    @State private var importing: Int? = nil

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 5), count: 4), spacing: 5) {
                ForEach(0..<12, id: \.self) { index in
                    pad(index)
                }
            }
            HStack(spacing: 10) {
                GK.label("NIVEL").frame(width: 40, alignment: .leading)
                HFader(value: Binding(get: { model.session.fxVolume ?? 0.8 }, set: { model.setFxLevel($0) }),
                       range: 0...1, fill: GK.accent)
                Text("\(Int((model.session.fxVolume ?? 0.8) * 100))").font(GK.mono(13))
                    .frame(width: 26, alignment: .trailing)
            }
        }
        .fileImporter(isPresented: Binding(get: { importing != nil }, set: { if !$0 { importing = nil } }),
                      allowedContentTypes: [.audio]) { result in
            if case .success(let url) = result, let index = importing { model.assignFx(index, from: url) }
            importing = nil
        }
    }

    private func pad(_ index: Int) -> some View {
        let pad = model.session.effectPads[index]
        let playing = model.fxPlaying.contains(index)
        return Button {
            if pad.isEmpty { importing = index } else { model.triggerFx(index) }
        } label: {
            VStack(spacing: 2) {
                if pad.isEmpty {
                    Image(systemName: "plus").font(.system(size: 15, weight: .bold)).foregroundStyle(GK.muted)
                } else {
                    Text(pad.name).font(GK.font(12, .bold)).lineLimit(2).multilineTextAlignment(.center)
                        .minimumScaleFactor(0.75)
                        .foregroundStyle(playing ? GK.onAccent : GK.text)
                    if pad.loops {
                        Image(systemName: "repeat").font(.system(size: 10, weight: .bold))
                            .foregroundStyle(playing ? GK.onAccent : GK.muted)
                    }
                }
            }
            .padding(4)
            .frame(maxWidth: .infinity).frame(height: 58)
            .background(playing ? GK.accent : (pad.isEmpty ? GK.well : Color(white: 0.2)),
                        in: RoundedRectangle(cornerRadius: 6))
            .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.black.opacity(0.6)))
            .overlay(alignment: .topLeading) {
                Text("\(index + 1)").font(GK.mono(9)).foregroundStyle(playing ? GK.onAccent : GK.muted).padding(4)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .contextMenu {
            Button { importing = index } label: {
                Label(pad.isEmpty ? "Elegir sonido…" : "Cambiar sonido…", systemImage: "waveform")
            }
            if !pad.isEmpty {
                Toggle(isOn: Binding(get: { pad.loops }, set: { model.setFxLoops(index, $0) })) {
                    Label("Repetir en bucle", systemImage: "repeat")
                }
                Menu {
                    ForEach([0.25, 0.5, 0.75, 1.0], id: \.self) { level in
                        Button { model.setFxPadVolume(index, level) } label: {
                            if abs(pad.volume - level) < 0.01 { Label("\(Int(level * 100))%", systemImage: "checkmark") }
                            else { Text("\(Int(level * 100))%") }
                        }
                    }
                } label: { Label("Volumen del pad", systemImage: "speaker.wave.2") }
                Button(role: .destructive) { model.clearFx(index) } label: { Label("Quitar", systemImage: "trash") }
            }
        }
        .accessibilityLabel(pad.isEmpty ? "Efecto \(index + 1), vacío" : "Efecto \(index + 1): \(pad.name)")
        .accessibilityHint(pad.isEmpty ? "Elige un sonido" : (pad.loops ? "Inicia o detiene el bucle" : "Toca el sonido"))
    }
}
