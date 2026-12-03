import SwiftUI

private enum StageColor {
    static let background = Color(red: 0.066, green: 0.078, blue: 0.115)
    static let panel = Color(red: 0.116, green: 0.132, blue: 0.187)
    static let control = Color(red: 0.19, green: 0.215, blue: 0.29)
    static let edge = Color.white.opacity(0.11)
    static let pale = Color(red: 0.74, green: 0.84, blue: 1)
    static let muted = Color(red: 0.61, green: 0.66, blue: 0.75)
    static let strips: [Color] = [
        Color(red: 1, green: 0.68, blue: 0.31), .green,
        Color(red: 0.32, green: 0.52, blue: 1),
        Color(red: 0.66, green: 0.45, blue: 0.95),
        Color(red: 0.95, green: 0.43, blue: 0.74),
        Color(red: 0.39, green: 0.79, blue: 0.77),
        Color(red: 0.78, green: 0.68, blue: 0.95),
        Color(red: 0.99, green: 0.55, blue: 0.63)
    ]
}

/// The live screen uses a compact setlist, tonic pad, channel strips and key zones.
/// It is intentionally branded and drawn as G-KEYS, with no third-party assets.
struct StageView: View {
    @EnvironmentObject private var model: PerformanceModel
    @State private var showingMIDI = false
    @State private var showingAudio = false
    @State private var showingEditor = false
    @State private var showingNotes = false

    var body: some View {
        GeometryReader { geo in
            VStack(spacing: 0) {
                topBar
                HStack(spacing: 7) {
                    sidebar.frame(width: max(250, geo.size.width * 0.245))
                    VStack(spacing: 7) {
                        if showingNotes { notesPanel } else { mixerPanel }
                        keyboardPanel.frame(height: 158)
                    }
                }
                .padding(.horizontal, 9).padding(.bottom, 9)
            }
            .background(StageColor.background.ignoresSafeArea())
            .foregroundStyle(.white)
        }
        .sheet(isPresented: $showingMIDI) { MIDISheet().environmentObject(model) }
        .sheet(isPresented: $showingAudio) { AudioSheet().environmentObject(model) }
        .sheet(isPresented: $showingEditor) { SongEditor().environmentObject(model) }
        .alert("Revisa el audio", isPresented: Binding(get: { model.error != nil },
                                                     set: { if !$0 { model.error = nil } })) {
            Button("Aceptar") { model.error = nil }
        } message: { Text(model.error ?? "") }
    }

    private var topBar: some View {
        HStack(spacing: 9) {
            HStack(spacing: 7) {
                Image(systemName: "waveform.path").foregroundStyle(StageColor.pale)
                Text("G-KEYS").font(.system(size: 18, weight: .black, design: .rounded)).tracking(1)
            }.frame(width: 165, alignment: .leading)
            HStack(spacing: 3) {
                Text("TONO").font(.system(size: 10, weight: .bold)).foregroundStyle(StageColor.muted)
                Text(NoteName.label(model.current?.key ?? 0))
                    .font(.system(size: 16, weight: .bold)).foregroundStyle(StageColor.pale)
            }.frame(width: 72)
            Spacer(minLength: 1)
            HStack(spacing: 0) {
                tab("EFECTOS", selected: !showingNotes) { showingNotes = false }
                tab("NOTAS", selected: showingNotes) { showingNotes = true }
            }.padding(3).background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
            Spacer(minLength: 1)
            Button { model.panic() } label: {
                Label("PANIC", systemImage: "speaker.slash.fill")
                    .font(.system(size: 11, weight: .bold))
            }.buttonStyle(.bordered).tint(StageColor.pale)
            HStack(spacing: 5) {
                Text("MASTER").font(.system(size: 9, weight: .bold)).foregroundStyle(StageColor.muted)
                Slider(value: Binding(get: { model.session.master }, set: { model.setMaster($0) }),
                       in: 0...1).tint(StageColor.pale).frame(width: 96)
                Text("\(Int(model.session.master * 100))%").font(.system(size: 10, design: .monospaced))
            }
            Button { showingAudio = true } label: { Image(systemName: "line.3.horizontal") }
                .buttonStyle(.bordered).tint(StageColor.pale)
        }
        .padding(.horizontal, 16).frame(height: 59)
    }

    private func tab(_ title: String, selected: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title).font(.system(size: 10, weight: .bold))
                .foregroundStyle(selected ? .white : StageColor.muted)
                .padding(.horizontal, 12).frame(height: 27)
                .background(selected ? StageColor.control : .clear,
                            in: RoundedRectangle(cornerRadius: 7))
        }.buttonStyle(.plain)
    }

    private var sidebar: some View {
        VStack(spacing: 7) {
            VStack(spacing: 0) {
                HStack {
                    Text("LISTA DEL SERVICIO").font(.system(size: 11, weight: .bold))
                    Spacer()
                    Image(systemName: "chevron.right").foregroundStyle(StageColor.muted)
                }.padding(13).frame(height: 43).background(StageColor.control)
                ScrollView {
                    LazyVStack(spacing: 1) {
                        ForEach(model.session.songs) { song in
                            Button { model.select(song.id) } label: {
                                HStack {
                                    Text(song.title).lineLimit(1)
                                    Spacer()
                                    if song.id == model.session.selected {
                                        Text(NoteName.label(song.key)).foregroundStyle(StageColor.pale)
                                    }
                                }
                                .font(.system(size: 11, weight: song.id == model.session.selected ? .bold : .regular))
                                .padding(.horizontal, 12).frame(height: 43)
                                .background(song.id == model.session.selected ? StageColor.control : .clear)
                            }.buttonStyle(.plain)
                        }
                    }
                }
                HStack {
                    Button("ANTERIOR") { model.step(-1) }
                    Spacer()
                    Button { model.addSong(); showingEditor = true } label: { Image(systemName: "plus.square") }
                    Spacer()
                    Button("SIGUIENTE") { model.step(1) }
                }
                .font(.system(size: 10, weight: .bold))
                .tint(StageColor.pale).padding(10).background(StageColor.control)
            }
            .frame(maxHeight: .infinity)
            .background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
            tonicPad
            HStack(spacing: 6) {
                Button { showingMIDI = true } label: {
                    Label("MIDI", systemImage: "cable.connector").frame(maxWidth: .infinity)
                }
                Button { showingAudio = true } label: {
                    Label("AUDIO", systemImage: "speaker.wave.2").frame(maxWidth: .infinity)
                }
            }.font(.system(size: 10, weight: .bold)).buttonStyle(.bordered).tint(StageColor.pale)
        }
    }

    private var tonicPad: some View {
        VStack(alignment: .leading, spacing: 9) {
            HStack {
                Text("PAD DE TONALIDAD").font(.system(size: 10, weight: .bold))
                Spacer()
                Button(model.padKey == nil ? "ACTIVAR" : "DETENER") {
                    if model.padKey == nil { model.togglePad(model.current?.key ?? 0) }
                    else { model.stopPad() }
                }.font(.system(size: 9, weight: .bold)).tint(StageColor.pale)
            }
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 4), count: 4), spacing: 4) {
                ForEach(0..<12, id: \.self) { key in
                    Button { model.togglePad(key) } label: {
                        Text(NoteName.label(key)).font(.system(size: 11, weight: .semibold))
                            .frame(maxWidth: .infinity).frame(height: 31)
                            .foregroundStyle(model.padKey == key ? StageColor.background : .white)
                            .background(model.padKey == key ? StageColor.pale : StageColor.control,
                                        in: RoundedRectangle(cornerRadius: 6))
                    }.buttonStyle(.plain)
                }
            }
            HStack(spacing: 6) {
                Text("PAD").font(.system(size: 9, weight: .bold))
                Slider(value: Binding(get: { model.session.padVolume }, set: { model.setPadVolume($0) }),
                       in: 0...0.6).tint(StageColor.pale)
                Text("\(Int(model.session.padVolume * 100))%").font(.system(size: 9, design: .monospaced))
            }.foregroundStyle(StageColor.muted)
        }
        .padding(10).background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
    }

    private var mixerPanel: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 8) {
                Text(model.current?.title ?? "Agrega una canción")
                    .font(.system(size: 11, weight: .bold)).lineLimit(1)
                Spacer()
                Button { showingEditor = true } label: {
                    Label("EDITAR PATCH", systemImage: "slider.horizontal.3")
                        .font(.system(size: 9, weight: .bold))
                }.tint(StageColor.pale)
            }.padding(.horizontal, 10).frame(height: 34)
            ScrollView(.horizontal) {
                HStack(spacing: 5) {
                    if let song = model.current {
                        ForEach(0..<8, id: \.self) { index in
                            channelStrip(index, layer: song.layers[index])
                        }
                    }
                }.frame(maxHeight: .infinity)
            }.scrollIndicators(.hidden)
            effectsRow
        }
        .background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
    }

    private func channelStrip(_ index: Int, layer: Layer) -> some View {
        let accent = StageColor.strips[index]
        return VStack(spacing: 0) {
            HStack {
                Text(Song.stripNames[index]).lineLimit(1).minimumScaleFactor(0.7)
                Spacer(minLength: 0)
                Button { showingEditor = true } label: {
                    Image(systemName: "slider.horizontal.3").foregroundStyle(accent)
                }.buttonStyle(.plain)
            }.font(.system(size: 10, weight: .bold)).padding(9).frame(height: 39)
            Rectangle().fill(accent).frame(height: 2)
            Menu {
                ForEach(Instrument.allCases) { sound in
                    Button(sound.label) {
                        guard var song = model.current else { return }
                        var changed = song.layers[index]; changed.instrument = sound
                        song.setLayer(changed, at: index); model.update(song, reload: true)
                    }
                }
            } label: {
                VStack(alignment: .leading, spacing: 3) {
                    Text("SONIDO").font(.system(size: 8)).foregroundStyle(StageColor.muted)
                    Text(layer.instrument.label).font(.system(size: 10, weight: .semibold))
                        .lineLimit(1).minimumScaleFactor(0.8)
                }.frame(maxWidth: .infinity, alignment: .leading)
            }.tint(.white).padding(8).frame(height: 54).background(StageColor.control)
            Button {
                guard var song = model.current else { return }
                var changed = song.layers[index]; changed.muted = !changed.isMuted
                song.setLayer(changed, at: index); model.update(song)
            } label: {
                Label(layer.isMuted ? "APAGADO" : "ACTIVO", systemImage: "power")
                    .font(.system(size: 9, weight: .bold))
                    .foregroundStyle(layer.isMuted ? StageColor.muted : accent)
                    .frame(maxWidth: .infinity).frame(height: 42)
                    .background(StageColor.control, in: RoundedRectangle(cornerRadius: 5))
            }.buttonStyle(.plain).padding(7)
            Text("ZONA \(layer.lowKey)–\(layer.highKey)")
                .font(.system(size: 8, design: .monospaced))
                .foregroundStyle(StageColor.muted).lineLimit(1)
            GeometryReader { geo in
                ZStack(alignment: .bottom) {
                    Capsule().fill(StageColor.control)
                    Capsule().fill(accent.opacity(layer.isMuted ? 0.25 : 0.8))
                        .frame(height: geo.size.height * layer.volume)
                }
                .frame(width: 9).frame(maxWidth: .infinity)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0).onChanged { value in
                    guard var song = model.current else { return }
                    var changed = song.layers[index]
                    changed.volume = min(1.0, max(0.0, 1.0 - Double(value.location.y / geo.size.height)))
                    song.setLayer(changed, at: index); model.update(song)
                })
            }.padding(.vertical, 8)
            Text("\(Int(layer.volume * 100)) %")
                .font(.system(size: 9, weight: .bold, design: .monospaced))
                .foregroundStyle(StageColor.muted).padding(.bottom, 8)
        }
        .frame(width: 112).frame(maxHeight: .infinity)
        .background(StageColor.background.opacity(0.45), in: RoundedRectangle(cornerRadius: 6))
    }

    private var effectsRow: some View {
        HStack(spacing: 7) {
            Text("REVERB").font(.system(size: 9, weight: .bold))
            Slider(value: Binding(get: { model.session.reverbAmount ?? 0.12 },
                                  set: { model.setReverb($0) }), in: 0...1).tint(StageColor.pale)
            Text("BRILLO").font(.system(size: 9, weight: .bold))
            Slider(value: Binding(get: { model.session.cutoffHz ?? 18_000 },
                                  set: { model.setCutoff($0) }), in: 500...18_000).tint(StageColor.pale)
            Text("\(Int(model.session.cutoffHz ?? 18_000)) Hz")
                .font(.system(size: 9, design: .monospaced))
        }
        .foregroundStyle(StageColor.muted)
        .padding(.horizontal, 10).frame(height: 41).background(StageColor.control)
    }

    private var notesPanel: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("NOTAS · \(model.current?.title ?? "")")
                .font(.system(size: 12, weight: .bold))
            TextEditor(text: Binding(get: { model.current?.notes ?? "" }, set: { value in
                guard var song = model.current else { return }
                song.notes = value; model.update(song)
            }))
            .font(.system(size: 15)).scrollContentBackground(.hidden)
            .padding(10).background(StageColor.control, in: RoundedRectangle(cornerRadius: 8))
        }.padding(15).frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
    }

    private var keyboardPanel: some View {
        VStack(spacing: 6) {
            HStack {
                Text("ZONAS DEL TECLADO").font(.system(size: 9, weight: .bold))
                Spacer()
                Text(model.midiSources > 0 ? "MIDI CONECTADO" : "CONECTA EL OXYGEN 61")
                    .font(.system(size: 9)).foregroundStyle(StageColor.muted)
            }
            GeometryReader { geo in
                ZStack(alignment: .topLeading) {
                    if let song = model.current {
                        ForEach(0..<8, id: \.self) { index in
                            let layer = song.layers[index]
                            if layer.volume > 0 && !layer.isMuted {
                                let start = min(1.0, max(0.0, Double(layer.lowKey - 48) / 48.0))
                                let end = min(1.0, max(0.0, Double(layer.highKey - 48) / 48.0))
                                Capsule().fill(StageColor.strips[index])
                                    .frame(width: max(0, geo.size.width * (end - start)), height: 4)
                                    .offset(x: geo.size.width * start, y: CGFloat(index * 5))
                            }
                        }
                    }
                }
            }.frame(height: 39)
            GeometryReader { geo in
                let keyWidth = geo.size.width / 28
                ZStack(alignment: .topLeading) {
                    HStack(spacing: 1) {
                        ForEach(0..<28, id: \.self) { index in
                            let notes = [0, 2, 4, 5, 7, 9, 11]
                            let note = 48 + (index / 7) * 12 + notes[index % 7]
                            Button { model.previewNote(UInt8(note)) } label: {
                                Text(index % 7 == 0 ? "C\(3 + index / 7)" : " ")
                                    .font(.system(size: 8, weight: .bold))
                                    .foregroundStyle(StageColor.background)
                                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomLeading)
                                    .padding(.bottom, 3)
                                    .background(Color(red: 0.89, green: 0.91, blue: 0.97),
                                                in: RoundedRectangle(cornerRadius: 3))
                            }.buttonStyle(.plain)
                        }
                    }
                    ForEach(0..<4, id: \.self) { octave in
                        ForEach([0, 1, 3, 4, 5], id: \.self) { whiteIndex in
                            let noteOffset = [1, 3, 6, 8, 10][[0, 1, 3, 4, 5].firstIndex(of: whiteIndex) ?? 0]
                            Button { model.previewNote(UInt8(48 + octave * 12 + noteOffset)) } label: {
                                RoundedRectangle(cornerRadius: 2).fill(StageColor.background)
                            }
                            .buttonStyle(.plain)
                            .frame(width: keyWidth * 0.58, height: geo.size.height * 0.62)
                            .offset(x: CGFloat(octave * 7 + whiteIndex + 1) * keyWidth - keyWidth * 0.29)
                        }
                    }
                }
            }
        }
        .padding(10).background(StageColor.panel, in: RoundedRectangle(cornerRadius: 9))
    }
}
