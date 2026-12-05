import SwiftUI
import UniformTypeIdentifiers

private enum Palette {
    static let background = Color(red: 0.066, green: 0.078, blue: 0.115)
    static let panel = Color(red: 0.116, green: 0.132, blue: 0.187)
    static let raised = Color(red: 0.19, green: 0.215, blue: 0.29)
    static let mint = Color(red: 0.74, green: 0.84, blue: 1)
    static let text = Color(red: 0.94, green: 0.96, blue: 0.94)
    static let muted = Color(red: 0.57, green: 0.62, blue: 0.65)
}

struct PerformanceView: View {
    @EnvironmentObject private var model: PerformanceModel
    @State private var showingMIDI = false
    @State private var showingEditor = false
    @State private var showingAudio = false
    var body: some View {
        GeometryReader { geometry in
            HStack(spacing: 0) {
                sidebar.frame(width: max(240, geometry.size.width * 0.23))
                Rectangle().fill(.white.opacity(0.08)).frame(width: 1)
                ScrollView {
                    VStack(alignment: .leading, spacing: 15) {
                        header
                        if let song = model.current {
                            songHeader(song)
                            mixerBoard(song)
                            effectsCard
                            pianoKeyboard
                            padCard
                            masterCard
                        } else {
                            ContentUnavailableView("Agrega una canción", systemImage: "music.note.list")
                        }
                    }
                    .frame(maxWidth: 1050)
                    .padding(22)
                    .frame(maxWidth: .infinity)
                }
            }
            .background(Palette.background.ignoresSafeArea())
            .foregroundStyle(Palette.text)
        }
        .sheet(isPresented: $showingMIDI) { MIDISheet().environmentObject(model) }
        .sheet(isPresented: $showingAudio) { AudioSheet().environmentObject(model) }
        .sheet(isPresented: $showingEditor) { SongEditor().environmentObject(model) }
        .overlay(alignment: .bottom) { SaveProblemBanner() }
        .alert("Aviso", isPresented: Binding(get: { model.error != nil },
                                                     set: { if !$0 { model.error = nil } })) {
            Button("Aceptar") { model.error = nil }
        } message: { Text(model.error ?? "") }
    }

    private var sidebar: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 10) {
                Image(systemName: "waveform.path").font(.title2).foregroundStyle(Palette.mint)
                VStack(alignment: .leading, spacing: 0) {
                    Text("G-KEYS").font(.system(size: 19, weight: .black, design: .rounded)).tracking(2.5)
                    Text("KEYS · EN VIVO").font(.system(size: 9, weight: .bold)).tracking(2.7).foregroundStyle(Palette.muted)
                }
            }.padding(.horizontal, 21).padding(.top, 28).padding(.bottom, 38)

            HStack {
                Text("LISTA DEL SERVICIO").font(.system(size: 11, weight: .bold)).tracking(1.4).foregroundStyle(Palette.muted)
                Spacer()
                Button { model.addSong(); showingEditor = true } label: {
                    Image(systemName: "plus.circle.fill").foregroundStyle(Palette.mint).font(.title3)
                }.accessibilityLabel("Agregar canción")
            }.padding(.horizontal, 20).padding(.bottom, 12)
            List {
                ForEach(Array(model.session.songs.enumerated()), id: \.element.id) { index, song in
                    Button { model.select(song.id) } label: {
                        HStack(spacing: 12) {
                            Text(String(format: "%02d", index + 1))
                                .font(.system(size: 12, weight: .bold, design: .monospaced))
                                .foregroundStyle(model.session.selected == song.id ? Palette.mint : Palette.muted)
                            VStack(alignment: .leading, spacing: 3) {
                                Text(song.title).font(.system(size: 14, weight: .semibold)).lineLimit(2)
                                Text("TONO \(NoteName.label(song.key))")
                                    .font(.system(size: 10, weight: .bold)).tracking(1.2).foregroundStyle(Palette.muted)
                            }
                            Spacer(minLength: 1)
                        }
                        .padding(.vertical, 12).padding(.horizontal, 10)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(model.session.selected == song.id ? Palette.raised : .clear,
                                    in: RoundedRectangle(cornerRadius: 12))
                    }
                    .buttonStyle(.plain)
                    .listRowBackground(Color.clear).listRowSeparator(.hidden)
                }
                .onMove(perform: model.move)
                .onDelete(perform: model.delete)
            }
            .scrollContentBackground(.hidden).listStyle(.plain)
            .environment(\.editMode, .constant(.active))
            Spacer(minLength: 8)
            VStack(alignment: .leading, spacing: 14) {
                HStack {
                    Circle().fill(model.midiSources > 0 ? Palette.mint : .orange).frame(width: 7, height: 7)
                    Text(model.midiSources > 0 ? "MIDI CONECTADO" : "CONECTA TU TECLADO")
                        .font(.system(size: 10, weight: .bold)).tracking(1).foregroundStyle(Palette.muted)
                }
                Button { showingMIDI = true } label: {
                    Label("Controles MIDI", systemImage: "slider.horizontal.3")
                        .font(.system(size: 13, weight: .semibold)).frame(maxWidth: .infinity, alignment: .leading)
                }.tint(Palette.text)
                Button { showingAudio = true } label: {
                    Label("Salida de audio", systemImage: "hifispeaker.and.homepod")
                        .font(.system(size: 13, weight: .semibold)).frame(maxWidth: .infinity, alignment: .leading)
                }.tint(Palette.text)
            }.padding(20)
        }
        .background(Palette.panel)
    }

    private var header: some View {
        HStack {
            VStack(alignment: .leading, spacing: 3) {
                Text("ESCENARIO / SERVICIO").font(.system(size: 10, weight: .bold))
                    .tracking(2).foregroundStyle(Palette.mint)
                Text("Tu sonido, listo para tocar.")
                    .font(.system(size: 15)).foregroundStyle(Palette.muted)
            }
            Spacer()
            Label("\(model.midiSources) MIDI", systemImage: "cable.connector")
                .font(.system(size: 12, weight: .medium))
                .foregroundStyle(model.midiSources > 0 ? Palette.mint : Palette.muted)
            Text("•  \(model.activeNotes) notas").font(.system(size: 12)).foregroundStyle(Palette.muted)
            Text("•  \(model.audioRoute?.output ?? "Audio")")
                .font(.system(size: 12)).foregroundStyle(model.audioRoute?.usb == true ? Palette.mint : Palette.muted)
                .lineLimit(1)
            Button { model.panic() } label: { Label("CORTAR AUDIO", systemImage: "stop.fill") }
                .font(.system(size: 11, weight: .bold)).buttonStyle(.bordered).tint(.orange)
        }
    }

    private func songHeader(_ song: Song) -> some View {
        HStack(alignment: .bottom) {
            VStack(alignment: .leading, spacing: 7) {
                Text("PATCH ACTUAL").font(.system(size: 11, weight: .bold))
                    .tracking(1.5).foregroundStyle(Palette.muted)
                Text(song.title).font(.system(size: 34, weight: .bold, design: .rounded)).lineLimit(1)
                Button { showingEditor = true } label: {
                    Label("Editar canción y sonidos", systemImage: "square.and.pencil")
                        .font(.system(size: 12, weight: .medium))
                }.tint(Palette.mint)
            }
            Spacer()
            Text(NoteName.label(song.key))
                .font(.system(size: 35, weight: .bold, design: .rounded))
                .foregroundStyle(Palette.mint)
                .frame(width: 70, height: 70)
                .background(Palette.mint.opacity(0.10), in: RoundedRectangle(cornerRadius: 16))
            HStack(spacing: 8) {
                Button { model.step(-1) } label: { Image(systemName: "backward.end.fill") }
                    .disabled(model.currentIndex == 0)
                Button { model.step(1) } label: { Image(systemName: "forward.end.fill") }
                    .disabled(model.currentIndex == model.session.songs.count - 1)
            }
            .font(.title3).buttonStyle(.bordered).tint(Palette.mint)
        }
        .padding(.bottom, 8)
    }

    private func layerCard(_ song: Song, number: Int, layer: Layer) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Text("SONIDO 0\(number)").font(.system(size: 11, weight: .bold)).tracking(2).foregroundStyle(Palette.muted)
                Spacer()
                Image(systemName: layer.instrument.symbol).foregroundStyle(Palette.mint)
            }
            Text(layer.soundName).font(.system(size: 17, weight: .semibold, design: .rounded)).lineLimit(1)
            Rectangle().fill(Palette.mint.opacity(0.35)).frame(height: 2)
            VStack(alignment: .leading, spacing: 6) {
                Label("MIDI · \(layer.lowKey)–\(layer.highKey)", systemImage: "pianokeys")
                Label("OCTAVA · \(layer.transpose >= 0 ? "+" : "")\(layer.transpose)", systemImage: "arrow.up.arrow.down")
            }
            .font(.system(size: 10, weight: .medium)).foregroundStyle(Palette.muted)
            Spacer(minLength: 6)
            Text("NIVEL").font(.system(size: 10, weight: .bold)).foregroundStyle(Palette.muted)
            GeometryReader { geo in
                ZStack(alignment: .bottom) {
                    Capsule().fill(Palette.raised)
                    Capsule().fill(Palette.mint).frame(height: geo.size.height * layer.volume)
                }
                .frame(width: 18, height: geo.size.height)
                .frame(maxWidth: .infinity)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0).onChanged { gesture in
                    guard var update = model.current else { return }
                    let value = min(1, max(0, 1 - gesture.location.y / geo.size.height))
                    if number == 1 { update.first.volume = value } else { update.second.volume = value }
                    model.update(update)
                })
            }.frame(height: 95)
            Text("\(Int(layer.volume * 100)) %")
                .font(.system(size: 13, weight: .bold, design: .monospaced))
                .frame(maxWidth: .infinity)
        }
        .padding(16).frame(maxWidth: .infinity).frame(height: 283)
        .background(Palette.panel, in: RoundedRectangle(cornerRadius: 14))
    }

    private func mixerBoard(_ song: Song) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    Text("MEZCLADOR DEL PATCH").font(.system(size: 11, weight: .bold))
                        .tracking(1.6).foregroundStyle(Palette.mint)
                    Text("Ocho capas · controla el volumen y silencia cada sonido")
                        .font(.system(size: 11)).foregroundStyle(Palette.muted)
                }
                Spacer()
                Label(model.midiSources > 0 ? "MIDI LISTO" : "MIDI DESCONECTADO", systemImage: "cable.connector")
                    .font(.system(size: 10, weight: .bold))
                    .foregroundStyle(model.midiSources > 0 ? Palette.mint : Palette.muted)
            }
            ScrollView(.horizontal) {
                HStack(spacing: 9) {
                    ForEach(0..<8, id: \.self) { index in
                        mixerStrip(index, layer: song.layers[index])
                    }
                }
                .padding(.vertical, 2)
            }
            .scrollIndicators(.hidden)
        }
        .padding(17).background(Palette.panel, in: RoundedRectangle(cornerRadius: 16))
    }

    private func mixerStrip(_ index: Int, layer: Layer) -> some View {
        VStack(spacing: 8) {
            Text(Song.stripNames[index]).font(.system(size: 10, weight: .bold))
                .foregroundStyle(layer.isMuted ? Palette.muted : Palette.text)
                .lineLimit(1).minimumScaleFactor(0.7)
            Menu {
                ForEach(Instrument.allCases) { sound in
                    Button(sound.label) {
                        guard var song = model.current else { return }
                        var changed = song.layers[index]
                        changed.instrument = sound
                        song.setLayer(changed, at: index)
                        model.update(song, reload: true)
                    }
                }
            } label: {
                Text(layer.soundName).font(.system(size: 9)).lineLimit(1)
                    .foregroundStyle(Palette.muted)
                    .frame(maxWidth: .infinity)
            }
            GeometryReader { geo in
                ZStack(alignment: .bottom) {
                    Capsule().fill(Palette.panel)
                    Capsule().fill(layer.isMuted ? Palette.muted : Palette.mint)
                        .frame(height: geo.size.height * layer.volume)
                }
                .frame(width: 17).frame(maxWidth: .infinity)
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0).onChanged { value in
                    guard var song = model.current else { return }
                    var changed = song.layers[index]
                    changed.volume = min(1.0, max(0.0, 1.0 - Double(value.location.y / geo.size.height)))
                    song.setLayer(changed, at: index)
                    model.update(song)
                })
            }.frame(height: 105)
            Text("\(Int(layer.volume * 100)) %")
                .font(.system(size: 10, weight: .bold, design: .monospaced))
            Button(layer.isMuted ? "ACTIVAR" : "SILENCIO") {
                guard var song = model.current else { return }
                var changed = song.layers[index]
                changed.muted = !changed.isMuted
                song.setLayer(changed, at: index)
                model.update(song)
            }
            .font(.system(size: 9, weight: .bold))
            .foregroundStyle(layer.isMuted ? .orange : Palette.muted)
        }
        .padding(9).frame(width: 103, height: 217)
        .background(Palette.raised, in: RoundedRectangle(cornerRadius: 11))
    }

    private var effectsCard: some View {
        HStack(spacing: 15) {
            VStack(alignment: .leading, spacing: 3) {
                Text("COLOR DEL PATCH").font(.system(size: 10, weight: .bold))
                    .tracking(1.3).foregroundStyle(Palette.mint)
                Text("Efectos generales").font(.system(size: 11)).foregroundStyle(Palette.muted)
            }.frame(width: 130, alignment: .leading)
            Text("REVERB").font(.system(size: 10, weight: .bold)).foregroundStyle(Palette.muted)
            Slider(value: Binding(get: { model.session.reverbAmount ?? 0.12 },
                                  set: { model.setReverb($0) }), in: 0...1).tint(Palette.mint)
            Text("HI CUT").font(.system(size: 10, weight: .bold)).foregroundStyle(Palette.muted)
            Slider(value: Binding(get: { model.session.cutoffHz ?? 18_000 },
                                  set: { model.setCutoff($0) }), in: 500...18_000).tint(Palette.mint)
            Text("\(Int(model.session.cutoffHz ?? 18_000)) Hz")
                .font(.system(size: 10, design: .monospaced)).foregroundStyle(Palette.muted)
        }
        .padding(15).background(Palette.panel, in: RoundedRectangle(cornerRadius: 13))
    }

    private var stageControls: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("CONTROL EN VIVO").font(.system(size: 11, weight: .bold)).tracking(1.3).foregroundStyle(Palette.mint)
            HStack {
                Image(systemName: "cable.connector").foregroundStyle(Palette.mint)
                Text(model.midiSources > 0 ? "MIDI LISTO" : "MIDI DESCONECTADO")
                    .font(.system(size: 10, weight: .bold)).lineLimit(1)
            }
            Divider().overlay(Palette.muted)
            Text("SALIDA").font(.system(size: 10, weight: .bold)).foregroundStyle(Palette.muted)
            Text(model.audioRoute?.output ?? "Detectando…").font(.system(size: 13, weight: .semibold)).lineLimit(2)
            Text("\(model.audioRoute?.sampleRate ?? 0) Hz  ·  \(model.audioRoute?.bufferMs ?? 0) ms")
                .font(.system(size: 10, design: .monospaced)).foregroundStyle(Palette.muted)
            Spacer()
            Button { showingAudio = true } label: {
                Label("CONFIGURAR AUDIO", systemImage: "slider.horizontal.3")
                    .font(.system(size: 10, weight: .bold)).frame(maxWidth: .infinity)
            }.buttonStyle(.bordered).tint(Palette.mint)
        }
        .padding(16).frame(maxWidth: .infinity).frame(height: 283)
        .background(Palette.panel, in: RoundedRectangle(cornerRadius: 14))
    }

    private var pianoKeyboard: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text("TECLADO DE PRUEBA").font(.system(size: 10, weight: .bold)).tracking(1.5).foregroundStyle(Palette.muted)
                Spacer()
                Text("TOCA UNA TECLA PARA ESCUCHAR").font(.system(size: 10)).foregroundStyle(Palette.muted)
            }
            HStack(spacing: 2) {
                ForEach(0..<14, id: \.self) { index in
                    let semitones = [0, 2, 4, 5, 7, 9, 11]
                    let note = 48 + (index / 7) * 12 + semitones[index % 7]
                    Button { model.previewNote(UInt8(note)) } label: {
                        VStack {
                            Spacer()
                            if index % 7 == 0 { Text("C\(3 + index / 7)").font(.system(size: 10, weight: .bold)) }
                        }
                        .foregroundStyle(Palette.background)
                        .frame(maxWidth: .infinity).frame(height: 76)
                        .background(Color(red: 0.87, green: 0.91, blue: 0.89), in: RoundedRectangle(cornerRadius: 5))
                    }.buttonStyle(.plain)
                }
            }
        }
        .padding(12).background(Palette.panel, in: RoundedRectangle(cornerRadius: 13))
    }

    private var padCard: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack {
                VStack(alignment: .leading, spacing: 4) {
                    Text("PAD DE TONALIDAD").font(.system(size: 11, weight: .bold)).tracking(1.5).foregroundStyle(Palette.mint)
                    Text("Sostén una atmósfera durante la transición")
                        .font(.system(size: 12)).foregroundStyle(Palette.muted)
                }
                Spacer()
                Button("DETENER") { model.stopPad() }
                    .font(.system(size: 11, weight: .bold)).tint(Palette.mint)
                    .disabled(model.padKey == nil)
            }
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 7), count: 12), spacing: 7) {
                ForEach(0..<12, id: \.self) { key in
                    Button { model.togglePad(key) } label: {
                        Text(NoteName.label(key)).font(.system(size: 13, weight: .bold))
                            .frame(maxWidth: .infinity).frame(height: 49)
                            .foregroundStyle(model.padKey == key ? Palette.background : Palette.text)
                            .background(model.padKey == key ? Palette.mint : Palette.raised,
                                        in: RoundedRectangle(cornerRadius: 10))
                    }.buttonStyle(.plain)
                }
            }
            HStack {
                Image(systemName: "speaker.wave.2").foregroundStyle(Palette.muted)
                Slider(value: Binding(get: { model.session.padVolume },
                                      set: { model.setPadVolume($0) }), in: 0...0.6).tint(Palette.mint)
                Text("\(Int(model.session.padVolume * 100)) %")
                    .font(.system(size: 11, design: .monospaced)).foregroundStyle(Palette.muted)
            }
        }
        .padding(21).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
    }

    private var masterCard: some View {
        HStack(spacing: 20) {
            Image(systemName: "waveform").font(.title2).foregroundStyle(Palette.mint)
            VStack(alignment: .leading, spacing: 3) {
                Text("SALIDA GENERAL").font(.system(size: 11, weight: .bold)).tracking(1).foregroundStyle(Palette.muted)
                Text("Volumen principal").font(.system(size: 15, weight: .semibold))
            }
            Slider(value: Binding(get: { model.session.master }, set: { model.setMaster($0) }),
                   in: 0...1).tint(Palette.mint)
            Text("\(Int(model.session.master * 100)) %")
                .font(.system(size: 13, weight: .bold, design: .monospaced)).frame(width: 48)
        }
        .padding(21).background(Palette.panel, in: RoundedRectangle(cornerRadius: 18))
    }
}

struct MIDISheet: View {
    @EnvironmentObject private var model: PerformanceModel
    @Environment(\.dismiss) private var dismiss
    @State private var picker: SoundTarget? = nil

    private var groups: [String] { ["Botones", "Pads de efectos", "Volumen y efectos", "Volumen de cada canal", "Activar / apagar canal"] }

    var body: some View {
        NavigationStack {
            List {
                Section {
                    Label("\(model.midiSources) entrada(s) MIDI conectada(s)", systemImage: "cable.connector")
                    MonitorRow(monitor: model.monitor)
                    Text("Toca cualquier botón, pad o fader del Oxygen y aquí verás qué envía. Así sabes qué asignar o ignorar.")
                        .font(.footnote).foregroundStyle(.secondary)
                }

                Section {
                    Picker("Canal del teclado", selection: Binding(
                        get: { model.session.keyboardChannel ?? -1 },
                        set: { model.setKeyboardChannel($0 < 0 ? nil : $0) })) {
                        Text("Todos").tag(-1)
                        ForEach(0..<16, id: \.self) { Text("Canal \($0 + 1)").tag($0) }
                    }
                } header: { Text("Teclado") } footer: {
                    Text("Si eliges un canal, solo las notas de ese canal tocan los sonidos. Las teclas del Oxygen usan el canal 1 normalmente.")
                }

                Section {
                    Button { picker = SoundTarget(id: 9) } label: {
                        LabeledContent("Sonido de percusión", value: model.session.drumSound?.name ?? "Elige un kit")
                    }
                    Picker("Canal de los pads", selection: Binding(
                        get: { model.session.percussionChannel }, set: { model.setDrumChannel($0) })) {
                        ForEach(0..<16, id: \.self) { Text("Canal \($0 + 1)").tag($0) }
                    }
                    Button(model.detectingDrumChannel ? "Toca un pad del Oxygen…" : "Detectar canal: tocar un pad") {
                        model.detectingDrumChannel ? model.cancelLearning() : model.detectDrumChannel()
                    }
                    HStack {
                        Text("Volumen")
                        Slider(value: Binding(get: { model.session.drumVolume ?? 0.8 }, set: { model.setDrumVolume($0) }), in: 0...1)
                    }
                } header: { Text("Pads de percusión") } footer: {
                    Text("Las notas del canal de los pads nunca tocan el piano. Elige un SF2 de batería (kit General MIDI): bombo, caja y platillos quedan solos en los pads.")
                }

                ForEach(groups, id: \.self) { group in
                    Section(group) {
                        ForEach(MIDIAction.allCases.filter { $0.group == group }) { action in
                            actionRow(action)
                        }
                    }
                }

                Section {
                    ForEach(model.bindings(for: .ignore)) { binding in
                        HStack {
                            Text(binding.controlLabel).monospacedDigit()
                            Spacer()
                            Button(role: .destructive) { model.removeBinding(binding) } label: { Text("Quitar") }
                        }
                    }
                    Button(model.learning == .ignore ? "Toca el botón que quieres silenciar…" : "Ignorar un botón o pad") {
                        model.learning == .ignore ? model.cancelLearning() : model.beginLearning(.ignore)
                    }
                } header: { Text("Controles ignorados") } footer: {
                    Text("Por ejemplo Play, Stop o Grabar: después de ignorarlos ya no suenan ni hacen nada.")
                }
            }
            .scrollContentBackground(.hidden).background(Palette.background)
            .navigationTitle("Controles MIDI")
            .toolbar { ToolbarItem(placement: .topBarTrailing) { Button("Listo") { model.cancelLearning(); dismiss() } } }
            .sheet(item: $picker) { target in SoundPickerView(target: target).environmentObject(model) }
        }
        .presentationDetents([.large])
    }

    private func actionRow(_ action: MIDIAction) -> some View {
        HStack {
            Text(action.label)
            Spacer()
            ForEach(model.bindings(for: action)) { binding in
                Text(binding.controlLabel).font(.footnote).foregroundStyle(Palette.mint).monospacedDigit()
                Button { model.removeBinding(binding) } label: {
                    Image(systemName: "xmark.circle").foregroundStyle(.secondary)
                }.buttonStyle(.plain).accessibilityLabel("Quitar asignación")
            }
            Button(model.learning == action ? "Toca el control…" : "Asignar") {
                model.learning == action ? model.cancelLearning() : model.beginLearning(action)
            }.buttonStyle(.bordered).tint(Palette.mint)
        }
    }
}

private struct MonitorRow: View {
    @ObservedObject var monitor: MIDIMonitor
    var body: some View {
        LabeledContent("Último mensaje", value: monitor.last?.label ?? "Esperando…").monospacedDigit()
    }
}

struct AudioSheet: View {
    @EnvironmentObject private var model: PerformanceModel
    @Environment(\.dismiss) private var dismiss
    @State private var exporting: GKeysBackupFile? = nil
    @State private var importing = false
    @State private var confirmData: Data? = nil
    var body: some View {
        NavigationStack {
            Form {
                Section("Salida activa") {
                    Label(model.audioRoute?.output ?? "Detectando salida…",
                          systemImage: model.audioRoute?.usb == true ? "cable.connector" : "speaker.wave.2")
                    LabeledContent("Canales de salida", value: "\(model.audioRoute?.channels ?? 0)")
                    LabeledContent("Frecuencia", value: "\(model.audioRoute?.sampleRate ?? 0) Hz")
                    LabeledContent("Búfer real", value: "\(model.audioRoute?.bufferMs ?? 0) ms")
                    Button("Probar audio (piano)") { model.testOutput() }
                        .tint(Palette.mint)
                }
                Section("Latencia") {
                    Picker("Búfer solicitado", selection: Binding(
                        get: { model.session.bufferMilliseconds },
                        set: { model.setBuffer($0) }
                    )) {
                        Text("5 ms · menor latencia").tag(5)
                        Text("10 ms · estable").tag(10)
                        Text("20 ms · máxima estabilidad").tag(20)
                    }
                    Text("iPadOS decide la salida USB activa y el tamaño final del búfer. Esta pantalla muestra los valores que realmente concedió el dispositivo.")
                        .font(.footnote).foregroundStyle(.secondary)
                }
                Section("Llevar tus canciones a otro iPad") {
                    Button("Exportar sesión…") { exporting = GKeysBackupFile(data: model.exportBackup() ?? Data()) }
                    Button("Importar sesión…") { importing = true }
                    Text("Guarda un archivo .gkeys con tus canciones, ajustes, controles MIDI y los sonidos de los pads de efectos. Los sonidos SF2 no van dentro: impórtalos también en el otro iPad y G-KEYS los encuentra por su nombre.")
                        .font(.footnote).foregroundStyle(.secondary)
                }
                Section("Conexión para el escenario") {
                    Text("iPad USB-C → hub USB-C con alimentación → Focusrite y Oxygen 61. Conecta las salidas L/R de la Focusrite a la consola, o prueba primero con audífonos en la Focusrite.")
                    Text("La app usa los primeros dos canales de la interfaz que iPadOS seleccione. La detección de USB no garantiza compatibilidad con todas las interfaces ni permite escoger otra salida dentro de la app.")
                        .font(.footnote).foregroundStyle(.secondary)
                }
            }
            .scrollContentBackground(.hidden).background(Palette.background)
            .navigationTitle("Salida de audio")
            .toolbar { ToolbarItem(placement: .topBarTrailing) { Button("Listo") { dismiss() } } }
        }
        .presentationDetents([.large])
        .fileExporter(isPresented: Binding(get: { exporting != nil }, set: { if !$0 { exporting = nil } }),
                      document: exporting, contentType: GKeysBackupFile.type,
                      defaultFilename: "Sesion G-KEYS") { _ in exporting = nil }
        .fileImporter(isPresented: $importing, allowedContentTypes: GKeysBackupFile.readableContentTypes) { result in
            guard case .success(let url) = result else { return }
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            confirmData = try? Data(contentsOf: url)
        }
        .confirmationDialog("¿Reemplazar las canciones y ajustes de este iPad por los de la sesión importada?",
                            isPresented: Binding(get: { confirmData != nil }, set: { if !$0 { confirmData = nil } }),
                            titleVisibility: .visible) {
            Button("Importar", role: .destructive) {
                if let data = confirmData, model.importBackup(data) { dismiss() }
                confirmData = nil
            }
            Button("Cancelar", role: .cancel) { confirmData = nil }
        }
    }
}

struct SongEditor: View {
    @EnvironmentObject private var model: PerformanceModel
    @Environment(\.dismiss) private var dismiss
    var body: some View {
        NavigationStack {
            Form {
                if model.current != nil {
                    Section("Canción") {
                        TextField("Nombre", text: Binding(get: { model.current?.title ?? "" },
                                                        set: { guard var s = model.current else { return }; s.title = $0; model.update(s) }))
                        Picker("Tonalidad", selection: Binding(get: { model.current?.key ?? 0 },
                                                               set: { guard var s = model.current else { return }; s.key = $0; model.update(s) })) {
                            ForEach(0..<12, id: \.self) { Text(NoteName.label($0)).tag($0) }
                        }
                    }
                    ForEach(0..<8, id: \.self) { index in layerEditor(index) }
                    Section { Text("El pad se puede detener o cambiar de tonalidad sin apagar las notas del teclado.")
                        .font(.footnote).foregroundStyle(.secondary) }
                }
            }
            .scrollContentBackground(.hidden).background(Palette.background)
            .navigationTitle("Preparar patch")
            .toolbar { ToolbarItem(placement: .topBarTrailing) { Button("Listo") { dismiss() } } }
        }
        .presentationDetents([.large])
    }

    @ViewBuilder private func layerEditor(_ index: Int) -> some View {
        if let song = model.current {
            let layer = song.layers[index]
            Section(Song.stripNames[index]) {
                LabeledContent("Sonido", value: layer.soundName)
                Text("Para cambiarlo, toca el nombre del sonido del canal en la pantalla de escenario.")
                    .font(.footnote).foregroundStyle(.secondary)
                Stepper("Nota inicial: \(layer.lowKey)", value: Binding(get: {
                    model.current?.layers[index].lowKey ?? 0
                }, set: { value in
                    guard var s = model.current else { return }
                    var changed = s.layers[index]; changed.lowKey = min(value, changed.highKey)
                    s.setLayer(changed, at: index)
                    model.update(s, reload: true)
                }), in: 0...127)
                Stepper("Nota final: \(layer.highKey)", value: Binding(get: {
                    model.current?.layers[index].highKey ?? 127
                }, set: { value in
                    guard var s = model.current else { return }
                    var changed = s.layers[index]; changed.highKey = max(value, changed.lowKey)
                    s.setLayer(changed, at: index)
                    model.update(s, reload: true)
                }), in: 0...127)
                Stepper("Transposición: \(layer.transpose)", value: Binding(get: {
                    model.current?.layers[index].transpose ?? 0
                }, set: { value in
                    guard var s = model.current else { return }
                    var changed = s.layers[index]; changed.transpose = value
                    s.setLayer(changed, at: index)
                    model.update(s, reload: true)
                }), in: -24...24)
            }
        }
    }
}


/// The .gkeys file written by "Exportar sesión…".
struct GKeysBackupFile: FileDocument {
    static let type = UTType(filenameExtension: "gkeys", conformingTo: .data) ?? .data
    static var readableContentTypes: [UTType] { [type, .json, .data] }
    var data: Data
    init(data: Data) { self.data = data }
    init(configuration: ReadConfiguration) throws { data = configuration.file.regularFileContents ?? Data() }
    func fileWrapper(configuration: WriteConfiguration) throws -> FileWrapper { FileWrapper(regularFileWithContents: data) }
}
