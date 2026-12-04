import SwiftUI

/// G-KEYS stage look: graphite surfaces, condensed type and colour cells,
/// sized for touch on stage (44 pt minimum targets).
enum GK {
    static let ground = Color(red: 0.086, green: 0.086, blue: 0.086)   // #161616
    static let bar = Color(red: 0.149, green: 0.149, blue: 0.149)      // #262626
    static let panel = Color(red: 0.137, green: 0.137, blue: 0.137)    // #232323
    static let strip = Color(red: 0.165, green: 0.165, blue: 0.165)    // #2A2A2A
    static let well = Color(red: 0.102, green: 0.102, blue: 0.102)     // #1A1A1A
    static let raised = Color(red: 0.212, green: 0.212, blue: 0.212)   // #363636
    static let track = Color(red: 0.227, green: 0.227, blue: 0.227)    // #3A3A3A
    static let line = Color(red: 0.063, green: 0.063, blue: 0.063)     // #101010
    static let text = Color(red: 0.902, green: 0.902, blue: 0.902)     // #E6E6E6
    static let muted = Color(red: 0.604, green: 0.604, blue: 0.604)    // #9A9A9A
    static let cap = Color(red: 0.949, green: 0.949, blue: 0.949)      // #F2F2F2
    static let accent = Color(red: 0.247, green: 0.780, blue: 0.710)   // #3FC7B5
    static let onAccent = Color(red: 0.055, green: 0.102, blue: 0.110) // #0E1A1C
    static let panic = Color(red: 0.898, green: 0.282, blue: 0.302)    // #E5484D
    static let ok = Color(red: 0.294, green: 0.847, blue: 0.396)       // #4BD865
    static let warn = Color(red: 0.910, green: 0.635, blue: 0.227)     // #E8A23A
    static let strips: [Color] = [
        Color(red: 0.910, green: 0.635, blue: 0.227), // #E8A23A
        Color(red: 0.247, green: 0.780, blue: 0.710), // #3FC7B5
        Color(red: 0.478, green: 0.655, blue: 1.000), // #7AA7FF
        Color(red: 0.663, green: 0.545, blue: 0.941), // #A98BF0
        Color(red: 0.906, green: 0.482, blue: 0.690), // #E77BB0
        Color(red: 0.369, green: 0.761, blue: 0.871), // #5EC2DE
        Color(red: 0.780, green: 0.698, blue: 0.961), // #C7B2F5
        Color(red: 0.941, green: 0.541, blue: 0.439)  // #F08A70
    ]

    static func font(_ size: CGFloat, _ weight: Font.Weight = .regular) -> Font {
        .system(size: size, weight: weight).width(.condensed)
    }
    static func mono(_ size: CGFloat, _ weight: Font.Weight = .medium) -> Font {
        .system(size: size, weight: weight, design: .monospaced)
    }
    static func label(_ text: String) -> some View {
        Text(text).font(font(12, .bold)).tracking(0.9).foregroundStyle(muted)
    }
    static func midiName(_ note: Int) -> String { "\(NoteName.label(note))\(note / 12 - 1)" }
}

struct StageView: View {
    @EnvironmentObject private var model: PerformanceModel
    @State private var showingMIDI = false
    @State private var showingAudio = false
    @State private var showingEditor = false
    @State private var showingNotes = false
    @State private var pickerTarget: SoundTarget? = nil
    @State private var showingTranspose = false

    var body: some View {
        VStack(spacing: 0) {
            topBar
            HStack(alignment: .top, spacing: 8) {
                sidebar.frame(width: 272)
                VStack(spacing: 8) {
                    if showingNotes { notesPanel } else { mixerPanel }
                    keyboardPanel.frame(height: 150)
                }
            }
            .padding(8)
        }
        .background(GK.ground.ignoresSafeArea())
        .foregroundStyle(GK.text)
        .sheet(isPresented: $showingMIDI) { MIDISheet().environmentObject(model) }
        .sheet(isPresented: $showingAudio) { AudioSheet().environmentObject(model) }
        .sheet(isPresented: $showingEditor) { SongEditor().environmentObject(model) }
        .sheet(item: $pickerTarget) { target in SoundPickerView(target: target).environmentObject(model) }
        .overlay(alignment: .bottom) { SaveProblemBanner() }
        .alert("Aviso", isPresented: Binding(get: { model.error != nil },
                                                     set: { if !$0 { model.error = nil } })) {
            Button("Aceptar") { model.error = nil }
        } message: { Text(model.error ?? "") }
    }

    // MARK: Top bar

    private var topBar: some View {
        HStack(spacing: 6) {
            ToolButton(label: "Canción anterior") { model.step(-1) } content: {
                Image(systemName: "chevron.left").font(.system(size: 16, weight: .bold))
            }
            VStack(alignment: .leading, spacing: 2) {
                Text("CANCIÓN \((model.currentIndex ?? 0) + 1) / \(model.session.songs.count)")
                    .font(GK.mono(11)).foregroundStyle(GK.muted)
                Text(model.current?.title ?? "Agrega una canción")
                    .font(GK.font(22, .bold)).lineLimit(1)
            }
            .frame(width: 150, alignment: .leading)
            ToolButton(label: "Canción siguiente") { model.step(1) } content: {
                Image(systemName: "chevron.right").font(.system(size: 16, weight: .bold))
            }
            VStack(spacing: 0) {
                GK.label("TONO")
                Text(NoteName.label(model.current?.key ?? 0))
                    .font(GK.font(26, .bold)).foregroundStyle(GK.accent)
            }
            .frame(width: 64, height: 52)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
            shiftControl("OCTAVA", value: model.current?.octaveShift ?? 0, down: { model.shiftOctave(-1) }, up: { model.shiftOctave(1) })
            transposeControl

            Spacer(minLength: 4)
            HStack(spacing: 0) {
                segment("Mezcla", selected: !showingNotes) { showingNotes = false }
                segment("Notas", selected: showingNotes) { showingNotes = true }
            }
            .padding(3).background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
            Spacer(minLength: 4)

            ToolButton(label: "Pánico: cortar todo el sonido") { model.panic() } content: {
                HStack(spacing: 8) {
                    RoundedRectangle(cornerRadius: 2).fill(GK.panic).frame(width: 12, height: 12)
                    Text("PÁNICO").font(GK.font(13, .bold)).tracking(0.4)
                }
            }
            HStack(spacing: 8) {
                GK.label("MASTER")
                HFader(value: Binding(get: { model.session.master }, set: { model.setMaster($0) }),
                       range: 0...1, fill: GK.text)
                    .frame(width: 60)
                Text("\(Int(model.session.master * 100))").font(GK.mono(14))
                    .frame(width: 26, alignment: .trailing)
            }
            .padding(.horizontal, 10).frame(height: 48)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
            ToolButton(label: "Ajustes de audio") { showingAudio = true } content: {
                Image(systemName: "line.3.horizontal").font(.system(size: 17, weight: .semibold))
            }
        }
        .padding(.horizontal, 12).frame(height: 68)
        .background(GK.bar)
        .overlay(alignment: .bottom) { Rectangle().fill(GK.line).frame(height: 1) }
    }

    private var soundingKey: Int { ((model.current?.key ?? 0) + (model.current?.transposeShift ?? 0) + 120) % 12 }

    private var transposeControl: some View {
        let shift = model.current?.transposeShift ?? 0
        return Button { showingTranspose = true } label: {
            VStack(spacing: 0) {
                GK.label("TRANSPOSE")
                HStack(spacing: 6) {
                    Text(NoteName.label(soundingKey)).font(GK.font(24, .bold))
                        .foregroundStyle(shift == 0 ? GK.text : GK.warn)
                    if shift != 0 {
                        Text(shift > 0 ? "+\(shift)" : "\(shift)").font(GK.mono(13, .bold)).foregroundStyle(GK.warn)
                    }
                    Image(systemName: "chevron.down").font(.system(size: 11, weight: .bold)).foregroundStyle(GK.muted)
                }
            }
            .frame(width: 150, height: 52)
            .background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
            .overlay(RoundedRectangle(cornerRadius: 6).stroke(shift == 0 ? Color.clear : GK.warn.opacity(0.6)))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Transponer: suena en \(NoteName.label(soundingKey))")
        .popover(isPresented: $showingTranspose) { transposeMenu }
    }

    private var transposeMenu: some View {
        let songKey = model.current?.key ?? 0
        return VStack(alignment: .leading, spacing: 12) {
            GK.label("TONO EN QUE QUIERES QUE SUENE")
            LazyVGrid(columns: Array(repeating: GridItem(.fixed(58), spacing: 6), count: 6), spacing: 6) {
                ForEach(0..<12, id: \.self) { key in
                    let selected = key == soundingKey
                    Button { model.transposeTo(key); showingTranspose = false } label: {
                        VStack(spacing: 0) {
                            Text(NoteName.label(key)).font(GK.font(19, .bold))
                            if key == songKey { Text("ORIGINAL").font(GK.font(8, .bold)) }
                        }
                        .frame(width: 58, height: 50)
                        .foregroundStyle(selected ? GK.onAccent : (key == songKey ? GK.accent : GK.text))
                        .background(selected ? GK.accent : Color(white: 0.2), in: RoundedRectangle(cornerRadius: 6))
                    }.buttonStyle(.plain)
                }
            }
            Button { model.transposeTo(songKey); showingTranspose = false } label: {
                Text("Volver al tono original (\(NoteName.label(songKey)))").font(GK.font(15, .bold))
                    .frame(maxWidth: .infinity).frame(height: 44)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 6))
            }.buttonStyle(.plain)
        }
        .padding(18)
        .frame(width: 418)
        .background(GK.panel)
        .presentationCompactAdaptation(.popover)
    }

    private func shiftControl(_ title: String, value: Int, down: @escaping () -> Void, up: @escaping () -> Void) -> some View {
        HStack(spacing: 0) {
            Button(action: down) {
                Image(systemName: "minus").font(.system(size: 18, weight: .bold))
                    .frame(width: 40, height: 44)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 5))
            }.buttonStyle(.plain).accessibilityLabel("\(title) menos")
            VStack(spacing: 0) {
                GK.label(title)
                Text(value > 0 ? "+\(value)" : "\(value)").font(GK.mono(20, .bold))
                    .foregroundStyle(value == 0 ? GK.text : GK.warn)
            }
            .frame(maxWidth: .infinity)
            Button(action: up) {
                Image(systemName: "plus").font(.system(size: 18, weight: .bold))
                    .frame(width: 40, height: 44)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 5))
            }.buttonStyle(.plain).accessibilityLabel("\(title) más")
        }
        .padding(4).frame(width: 150, height: 52)
        .background(GK.ground, in: RoundedRectangle(cornerRadius: 6))
    }

    private func segment(_ title: String, selected: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title).font(GK.font(14, .bold))
                .foregroundStyle(selected ? GK.onAccent : Color(white: 0.74))
                .padding(.horizontal, 12).frame(height: 38)
                .background(selected ? GK.accent : .clear, in: RoundedRectangle(cornerRadius: 4))
                .contentShape(Rectangle())
        }.buttonStyle(.plain)
    }

    // MARK: Sidebar

    private var sidebar: some View {
        VStack(spacing: 8) {
            VStack(spacing: 0) {
                HStack {
                    GK.label("LISTA DEL SERVICIO")
                    Spacer()
                    Button { model.addSong(); showingEditor = true } label: {
                        Text("+ Agregar").font(GK.font(14, .bold)).foregroundStyle(GK.accent)
                            .padding(.horizontal, 8).frame(height: 40).contentShape(Rectangle())
                    }.buttonStyle(.plain)
                }
                .padding(.leading, 12).padding(.trailing, 4).frame(height: 44)
                .overlay(alignment: .bottom) { Rectangle().fill(GK.line).frame(height: 1) }
                ScrollView {
                    LazyVStack(spacing: 0) {
                        ForEach(Array(model.session.songs.enumerated()), id: \.element.id) { index, song in
                            songRow(index, song)
                        }
                    }
                }
            }
            .frame(maxHeight: .infinity)
            .background(GK.panel, in: RoundedRectangle(cornerRadius: 8))
            .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))

            tonicPad

            HStack(spacing: 8) {
                statusButton(model.midiSources > 0 ? "MIDI conectado" : "Conecta el teclado",
                             on: model.midiSources > 0) { showingMIDI = true }
                statusButton(model.audioRoute?.output ?? "Audio",
                             on: model.audioRoute?.usb == true) { showingAudio = true }
            }
        }
    }

    private func songRow(_ index: Int, _ song: Song) -> some View {
        let selected = song.id == model.session.selected
        return Button { model.select(song.id) } label: {
            HStack(spacing: 10) {
                Text(String(format: "%02d", index + 1)).font(GK.mono(12))
                    .foregroundStyle(selected ? GK.accent : Color(white: 0.54))
                    .frame(width: 22, alignment: .leading)
                Text(song.title).font(GK.font(16, selected ? .bold : .regular)).lineLimit(1)
                Spacer(minLength: 4)
                Text(NoteName.label(song.key)).font(GK.font(15, .bold))
                    .foregroundStyle(selected ? GK.accent : Color(white: 0.74))
                    .frame(minWidth: 34).frame(height: 28)
                    .background(selected ? GK.ground : Color(white: 0.11),
                                in: RoundedRectangle(cornerRadius: 4))
            }
            .padding(.horizontal, 12).frame(height: 56)
            .background(selected ? GK.raised : .clear)
            .overlay(alignment: .leading) {
                if selected { Rectangle().fill(GK.accent).frame(width: 3) }
            }
            .overlay(alignment: .bottom) { Rectangle().fill(GK.well).frame(height: 1) }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .contextMenu {
            Button("Editar canción y sonidos") { model.select(song.id); showingEditor = true }
            Button("Eliminar", role: .destructive) { model.delete(at: IndexSet(integer: index)) }
        }
    }

    private var tonicPad: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                GK.label("PAD DE TONALIDAD")
                Spacer()
                Text(model.padKey.map { "SONANDO · \(NoteName.label($0))" } ?? "DETENIDO")
                    .font(GK.mono(11)).foregroundStyle(model.padKey == nil ? Color(white: 0.54) : GK.accent)
            }
            Button { pickerTarget = SoundTarget(id: 8) } label: {
                HStack {
                    Text(model.session.padSound?.name ?? "Sin sonido").font(GK.font(14, .bold)).lineLimit(1)
                    Spacer()
                    Image(systemName: "chevron.right").font(.system(size: 13, weight: .bold)).foregroundStyle(GK.muted)
                }
                .padding(.horizontal, 12).frame(height: 40)
                .background(GK.raised, in: RoundedRectangle(cornerRadius: 6))
                .contentShape(Rectangle())
            }.buttonStyle(.plain)
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 5), count: 6), spacing: 5) {
                ForEach(0..<12, id: \.self) { key in
                    let active = model.padKey == key
                    let songKey = model.current?.key == key
                    Button { model.togglePad(key) } label: {
                        Text(NoteName.label(key)).font(GK.font(15, .bold))
                            .frame(maxWidth: .infinity).frame(height: 44)
                            .foregroundStyle(active ? GK.onAccent : (songKey ? GK.accent : GK.text))
                            .background(active ? GK.accent : (songKey ? GK.track : Color(white: 0.2)),
                                        in: RoundedRectangle(cornerRadius: 5))
                            .overlay(RoundedRectangle(cornerRadius: 5).stroke(Color.black.opacity(0.6)))
                    }.buttonStyle(.plain)
                }
            }
            HStack(spacing: 10) {
                GK.label("NIVEL").frame(width: 40, alignment: .leading)
                HFader(value: Binding(get: { model.session.padVolume }, set: { model.setPadVolume($0) }),
                       range: 0...0.6, fill: GK.accent)
                Text("\(Int(model.session.padVolume * 100))").font(GK.mono(13))
                    .frame(width: 26, alignment: .trailing)
            }
        }
        .padding(12)
        .background(GK.panel, in: RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))
    }

    private func statusButton(_ title: String, on: Bool, action: @escaping () -> Void) -> some View {
        ToolButton(label: title, action: action) {
            HStack(spacing: 8) {
                Circle().fill(on ? GK.ok : Color.orange).frame(width: 8, height: 8)
                Text(title).font(GK.font(13, .bold)).lineLimit(1).minimumScaleFactor(0.8)
                Spacer(minLength: 0)
            }
        }
    }

    // MARK: Mixer

    private var mixerPanel: some View {
        VStack(spacing: 0) {
            HStack(spacing: 1) {
                if let song = model.current {
                    ForEach(0..<8, id: \.self) { index in
                        channelStrip(index, layer: song.layers[index])
                    }
                } else {
                    Text("Agrega una canción para empezar").font(GK.font(18)).foregroundStyle(GK.muted)
                        .frame(maxWidth: .infinity, maxHeight: .infinity)
                }
            }
            .background(GK.line)
            .frame(maxHeight: .infinity)
            effectsRow
        }
        .background(GK.panel)
        .clipShape(RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))
    }

    private func channelStrip(_ index: Int, layer: Layer) -> some View {
        let color = GK.strips[index]
        let dimmed = layer.isMuted || layer.volume <= 0.001
        return VStack(spacing: 0) {
            Button { showingEditor = true } label: {
                Text(Song.stripNames[index]).font(GK.font(13, .bold)).tracking(0.5)
                    .foregroundStyle(Color(white: 0.07)).lineLimit(1).minimumScaleFactor(0.7)
                    .padding(.horizontal, 8).frame(maxWidth: .infinity, alignment: .leading)
                    .frame(height: 30).background(color)
            }.buttonStyle(.plain)

            Button { pickerTarget = SoundTarget(id: index) } label: {
                VStack(alignment: .leading, spacing: 2) {
                    Text(layer.soundName).font(GK.font(14, .medium)).lineLimit(1)
                        .minimumScaleFactor(0.8).foregroundStyle(GK.text)
                    Text("\(GK.midiName(layer.lowKey)) – \(GK.midiName(layer.highKey))")
                        .font(GK.mono(11)).foregroundStyle(GK.muted).lineLimit(1).minimumScaleFactor(0.8)
                }
                .padding(.horizontal, 8).padding(.vertical, 7)
                .frame(maxWidth: .infinity, minHeight: 48, alignment: .leading)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .overlay(alignment: .bottom) { Rectangle().fill(Color(white: 0.1)).frame(height: 1) }

            HStack(spacing: 4) {
                Text("REV").font(GK.mono(10))
                Slider(value: Binding(get: { layer.insertReverb ?? 0 }, set: { value in
                    guard var song = model.current else { return }
                    var changed = song.layers[index]
                    changed.insertReverb = value
                    song.setLayer(changed, at: index)
                    model.update(song)
                }), in: 0...1)
                .accessibilityLabel("Reverb del canal")
            }
            .padding(.horizontal, 6)
            .frame(height: 28)

            VFader(value: Binding(get: { layer.volume }, set: { newValue in
                guard var song = model.current else { return }
                var changed = song.layers[index]; changed.volume = newValue
                song.setLayer(changed, at: index); model.update(song)
            }), color: color)
            .padding(.top, 12).padding(.bottom, 8)

            Text("\(Int(layer.volume * 100))").font(GK.mono(20, .bold)).padding(.bottom, 8)

            Button {
                guard var song = model.current else { return }
                var changed = song.layers[index]; changed.muted = !changed.isMuted
                song.setLayer(changed, at: index); model.update(song)
            } label: {
                Text(layer.isMuted ? "APAGADO" : "ACTIVO").font(GK.font(13, .bold)).tracking(0.5)
                    .foregroundStyle(layer.isMuted ? Color(white: 0.54) : color)
                    .frame(maxWidth: .infinity).frame(height: 44)
                    .background(layer.isMuted ? GK.well : GK.raised, in: RoundedRectangle(cornerRadius: 5))
                    .overlay(RoundedRectangle(cornerRadius: 5).stroke(Color.black.opacity(0.6)))
            }
            .buttonStyle(.plain).padding(.horizontal, 6).padding(.bottom, 8)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(GK.strip)
        .opacity(dimmed ? 0.5 : 1)
    }

    private var effectsRow: some View {
        HStack(spacing: 14) {
            GK.label("REVERB")
            HFader(value: Binding(get: { model.session.reverbAmount ?? 0.12 }, set: { model.setReverb($0) }),
                   range: 0...1, fill: GK.text)
            Text("\(Int((model.session.reverbAmount ?? 0.12) * 100))").font(GK.mono(13))
                .frame(width: 28, alignment: .leading)
            GK.label("BRILLO").padding(.leading, 10)
            HFader(value: Binding(get: { model.session.cutoffHz ?? 18_000 }, set: { model.setCutoff($0) }),
                   range: 500...18_000, fill: GK.text)
            Text(String(format: "%.1f kHz", (model.session.cutoffHz ?? 18_000) / 1000)).font(GK.mono(13))
                .frame(width: 70, alignment: .leading)
        }
        .padding(.horizontal, 14).frame(height: 54)
        .background(GK.bar)
        .overlay(alignment: .top) { Rectangle().fill(GK.line).frame(height: 1) }
    }

    // MARK: Notes

    private var notesPanel: some View {
        VStack(alignment: .leading, spacing: 12) {
            GK.label("NOTAS · \(model.current?.title ?? "")")
            TextEditor(text: Binding(get: { model.current?.notes ?? "" }, set: { value in
                guard var song = model.current else { return }
                song.notes = value; model.update(song)
            }))
            .font(.system(size: 22)).lineSpacing(6).scrollContentBackground(.hidden)
            .padding(12)
            .background(GK.well, in: RoundedRectangle(cornerRadius: 6))
            .overlay(RoundedRectangle(cornerRadius: 6).stroke(GK.line))
        }
        .padding(.horizontal, 24).padding(.vertical, 20)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(GK.panel, in: RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))
    }

    // MARK: Keyboard

    private var keyboardPanel: some View {
        VStack(spacing: 6) {
            HStack {
                GK.label("ZONAS DEL TECLADO")
                Spacer()
                Text("C3 – C7").font(GK.mono(11)).foregroundStyle(GK.muted)
            }
            GeometryReader { geo in
                VStack(alignment: .leading, spacing: 3) {
                    if let song = model.current {
                        ForEach(0..<8, id: \.self) { index in
                            let layer = song.layers[index]
                            if layer.volume > 0 && !layer.isMuted {
                                let start = min(1.0, max(0.0, Double(layer.lowKey - 48) / 48.0))
                                let end = min(1.0, max(0.0, Double(layer.highKey - 48) / 48.0))
                                Capsule().fill(GK.strips[index])
                                    .frame(width: max(0, geo.size.width * (end - start)), height: 5)
                                    .offset(x: geo.size.width * start)
                            }
                        }
                    }
                }
            }
            .frame(height: 13)
            GeometryReader { geo in
                let keyWidth = (geo.size.width + 2) / 28
                ZStack(alignment: .topLeading) {
                    HStack(spacing: 2) {
                        ForEach(0..<28, id: \.self) { index in
                            let steps = [0, 2, 4, 5, 7, 9, 11]
                            let note = 48 + (index / 7) * 12 + steps[index % 7]
                            Button { model.previewNote(UInt8(note)) } label: {
                                Text(index % 7 == 0 ? "C\(3 + index / 7)" : " ")
                                    .font(GK.font(10, .bold)).foregroundStyle(Color(white: 0.23))
                                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomLeading)
                                    .padding(.leading, 4).padding(.bottom, 4)
                                    .background(Color(white: 0.925),
                                                in: UnevenRoundedRectangle(bottomLeadingRadius: 4, bottomTrailingRadius: 4))
                            }.buttonStyle(.plain)
                        }
                    }
                    ForEach(0..<4, id: \.self) { octave in
                        ForEach([0, 1, 3, 4, 5], id: \.self) { whiteIndex in
                            let offset = [1, 3, 6, 8, 10][[0, 1, 3, 4, 5].firstIndex(of: whiteIndex) ?? 0]
                            Button { model.previewNote(UInt8(48 + octave * 12 + offset)) } label: {
                                UnevenRoundedRectangle(bottomLeadingRadius: 3, bottomTrailingRadius: 3)
                                    .fill(GK.ground)
                            }
                            .buttonStyle(.plain)
                            .frame(width: keyWidth * 0.56, height: geo.size.height * 0.6)
                            .offset(x: CGFloat(octave * 7 + whiteIndex + 1) * keyWidth - keyWidth * 0.28 - 1)
                        }
                    }
                }
            }
        }
        .padding(.horizontal, 12).padding(.vertical, 10)
        .background(GK.panel, in: RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))
    }
}

// MARK: - Controls

/// Dark raised 44 pt button used across the top bar and sidebar.
struct ToolButton<Content: View>: View {
    let label: String
    let action: () -> Void
    @ViewBuilder let content: () -> Content
    var body: some View {
        Button(action: action) {
            content()
                .foregroundStyle(GK.text)
                .padding(.horizontal, 14)
                .frame(minWidth: 44, minHeight: 44)
                .background(GK.raised, in: RoundedRectangle(cornerRadius: 6))
                .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.black.opacity(0.7)))
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(label)
    }
}

/// Horizontal fader with a flat cap; the whole height is touchable.
struct HFader: View {
    @Binding var value: Double
    let range: ClosedRange<Double>
    let fill: Color
    var body: some View {
        GeometryReader { geo in
            let span = range.upperBound - range.lowerBound
            let fraction = min(1, max(0, (value - range.lowerBound) / span))
            let x = geo.size.width * fraction
            ZStack(alignment: .leading) {
                Capsule().fill(GK.track).frame(height: 8)
                Capsule().fill(fill).frame(width: max(8, x), height: 8)
                RoundedRectangle(cornerRadius: 3).fill(GK.cap)
                    .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black.opacity(0.8)))
                    .frame(width: 12, height: 28)
                    .offset(x: min(max(0, x - 6), geo.size.width - 12))
            }
            .frame(maxHeight: .infinity)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onChanged { drag in
                let f = min(1, max(0, drag.location.x / geo.size.width))
                value = range.lowerBound + f * span
            })
        }
        .frame(height: 44)
    }
}

/// Wide vertical channel fader (40 pt track) with a cap at the level.
struct VFader: View {
    @Binding var value: Double
    let color: Color
    var body: some View {
        GeometryReader { geo in
            let inner = geo.size.height - 6
            let level = inner * min(1, max(0, value))
            ZStack(alignment: .bottom) {
                RoundedRectangle(cornerRadius: 6).fill(GK.well)
                    .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color.black.opacity(0.8)))
                    .frame(width: 40)
                RoundedRectangle(cornerRadius: 4).fill(color.opacity(0.85))
                    .frame(width: 34, height: level)
                    .padding(.bottom, 3)
                RoundedRectangle(cornerRadius: 3).fill(GK.cap)
                    .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black.opacity(0.8)))
                    .frame(width: 52, height: 10)
                    .offset(y: -max(0, level - 2))
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onChanged { drag in
                value = min(1, max(0, 1 - Double(drag.location.y / geo.size.height)))
            })
        }
    }
}

struct SaveProblemBanner: View {
    @EnvironmentObject private var model: PerformanceModel
    var body: some View {
        if let message = model.saveProblem {
            HStack(spacing: 10) {
                Image(systemName: "externaldrive.badge.exclamationmark")
                Text(message).font(.system(size: 14, weight: .medium)).fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 8)
                Button("Reintentar") { model.saveNow() }.font(.system(size: 14, weight: .semibold))
            }
            .foregroundStyle(.black)
            .padding(.horizontal, 16).padding(.vertical, 10)
            .background(Color.orange, in: RoundedRectangle(cornerRadius: 8))
            .padding(.horizontal, 16).padding(.bottom, 12)
            .allowsHitTesting(true)
        }
    }
}
