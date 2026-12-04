import SwiftUI
import UniformTypeIdentifiers

/// Identifies what the sound picker is choosing for: 0-7 a channel, 8 the tonic pad.
struct SoundTarget: Identifiable {
    let id: Int
    var title: String { id == 9 ? "PERCUSIÓN" : id == 8 ? "PAD DE TONALIDAD" : Song.stripNames[id] }
    var color: Color { id == 9 ? GK.warn : id == 8 ? GK.accent : GK.strips[id] }
}

struct SoundPickerView: View {
    private func octaveButtons(_ entry: SoundEntry) -> some View {
        HStack(spacing: 4) {
            Button { model.shiftSoundOctave(entry.ref, by: -1) } label: {
                Image(systemName: "arrow.down").font(.system(size: 13, weight: .bold)).frame(width: 34, height: 30)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 5))
            }.buttonStyle(.plain).accessibilityLabel("Bajar una octava este sonido")
            Button { model.shiftSoundOctave(entry.ref, by: 1) } label: {
                Image(systemName: "arrow.up").font(.system(size: 13, weight: .bold)).frame(width: 34, height: 30)
                    .background(GK.raised, in: RoundedRectangle(cornerRadius: 5))
            }.buttonStyle(.plain).accessibilityLabel("Subir una octava este sonido")
        }
    }

    @EnvironmentObject private var model: PerformanceModel
    @Environment(\.dismiss) private var dismiss
    let target: SoundTarget
    @State private var category: String
    @State private var deleting: SoundEntry? = nil

    init(target: SoundTarget) {
        self.target = target
        _category = State(initialValue: target.id == 9 ? "Percusión" : "Todos")
    }
    @State private var query = ""
    @State private var importing = false
    @State private var message: String? = nil

    private var current: SoundRef? {
        if target.id == 8 { return model.session.padSound }
        if target.id == 9 { return model.session.drumSound }
        return model.current?.layers[target.id].sound
    }

    private var visible: [SoundEntry] {
        model.library.filter { entry in
            (category == "Todos" || entry.category == category)
            && (query.isEmpty || entry.ref.name.localizedCaseInsensitiveContains(query))
        }
    }

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                HStack(spacing: 6) {
                    ForEach(SoundLibrary.categories, id: \.self) { name in
                        Button { category = name } label: {
                            Text(name).font(GK.font(14, .bold))
                                .foregroundStyle(category == name ? GK.onAccent : Color(white: 0.74))
                                .padding(.horizontal, 14).frame(height: 36)
                                .background(category == name ? GK.accent : GK.raised, in: Capsule())
                        }.buttonStyle(.plain)
                    }
                    Spacer()
                }
                .padding(.horizontal, 16).padding(.vertical, 10)

                if model.library.isEmpty {
                    VStack(spacing: 10) {
                        Text("Todavía no hay sonidos").font(GK.font(20, .bold))
                        Text("Toca «Importar SF2» y elige tus archivos .sf2 en la app Archivos.")
                            .font(GK.font(15)).foregroundStyle(GK.muted)
                    }.frame(maxWidth: .infinity, maxHeight: .infinity)
                } else {
                    List(visible) { entry in
                        HStack(spacing: 12) {
                            Button {
                                model.setSound(entry.ref, at: target.id)
                                dismiss()
                            } label: {
                                HStack(spacing: 12) {
                                    Image(systemName: entry.ref == current ? "checkmark.circle.fill" : "circle")
                                        .foregroundStyle(entry.ref == current ? target.color : Color(white: 0.35))
                                    VStack(alignment: .leading, spacing: 3) {
                                        Text(entry.ref.name).font(GK.font(17, entry.ref == current ? .bold : .regular))
                                            .foregroundStyle(GK.text)
                                        Text(entry.source).font(GK.mono(11)).foregroundStyle(GK.muted)
                                    }
                                    Spacer()
                                    Text(entry.category).font(GK.font(14)).foregroundStyle(Color(white: 0.74))
                                        .frame(width: 80, alignment: .leading)
                                    Text(ByteCountFormatter.string(fromByteCount: entry.bytes, countStyle: .file))
                                        .font(GK.mono(12)).foregroundStyle(GK.muted).frame(width: 76, alignment: .trailing)
                                }
                                .padding(.vertical, 6).contentShape(Rectangle())
                            }
                            .buttonStyle(.plain)
                            let octave = model.soundOctave(entry.ref)
                            Text(octave == 0 ? "OCT 0" : octave > 0 ? "OCT +\(octave)" : "OCT \(octave)")
                                .font(GK.mono(12, .bold)).foregroundStyle(octave == 0 ? GK.muted : GK.warn)
                                .frame(width: 60)
                            octaveButtons(entry)
                        }
                        .listRowBackground(entry.ref == current ? GK.raised : GK.panel)
                        .swipeActions(edge: .trailing) {
                            Button(role: .destructive) { deleting = entry } label: { Label("Eliminar", systemImage: "trash") }
                        }
                        .contextMenu {
                            Button { model.shiftSoundOctave(entry.ref, by: 1) } label: { Label("Subir una octava", systemImage: "arrow.up") }
                            Button { model.shiftSoundOctave(entry.ref, by: -1) } label: { Label("Bajar una octava", systemImage: "arrow.down") }
                            Button { model.shiftSoundOctave(entry.ref, by: nil) } label: { Label("Octava original", systemImage: "arrow.uturn.backward") }
                            Button(role: .destructive) { deleting = entry } label: { Label("Eliminar de la biblioteca", systemImage: "trash") }
                        }
                    }
                    .listStyle(.plain).scrollContentBackground(.hidden)
                    .searchable(text: $query, prompt: "Buscar sonido")
                }
            }
            .background(GK.ground)
            .navigationTitle("Sonido para \(target.title)")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button { importing = true } label: { Label("Importar SF2", systemImage: "square.and.arrow.down") }
                }
                ToolbarItem(placement: .topBarTrailing) { Button("Listo") { dismiss() } }
            }
            .fileImporter(isPresented: $importing,
                          allowedContentTypes: [UTType(filenameExtension: "sf2") ?? .data, .data],
                          allowsMultipleSelection: true) { result in
                if case .success(let urls) = result {
                    let result = model.importSounds(urls)
                    var text = result.copied == 1 ? "Se importó 1 archivo." : "Se importaron \(result.copied) archivos."
                    if result.duplicates > 0 {
                        text += result.duplicates == 1 ? " 1 ya estaba en la biblioteca." : " \(result.duplicates) ya estaban en la biblioteca."
                    }
                    message = text
                }
            }
            .alert(message ?? "", isPresented: Binding(get: { message != nil }, set: { if !$0 { message = nil } })) {
                Button("Aceptar") { message = nil }
            }
            .confirmationDialog(deleting.map { "¿Eliminar «\($0.ref.file)» de la biblioteca?" } ?? "",
                                isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } }),
                                titleVisibility: .visible) {
                Button("Eliminar", role: .destructive) {
                    if let entry = deleting { model.deleteSound(entry) }
                    deleting = nil
                }
                Button("Cancelar", role: .cancel) { deleting = nil }
            } message: {
                Text("Los canales que lo usan cambian a otro de tus sonidos.")
            }
        }
        .preferredColorScheme(.dark)
        .presentationDetents([.large])
    }
}
