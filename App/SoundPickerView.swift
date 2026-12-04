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

    @ViewBuilder
    private func row(_ entry: SoundEntry) -> some View {
        let selected = entry.ref == current
        let octave = model.soundOctave(entry.ref)
        HStack(spacing: 12) {
            Button {
                model.setSound(entry.ref, at: target.id)
                dismiss()
            } label: {
                rowLabel(entry, selected: selected)
            }
            .buttonStyle(.plain)
            Text(octaveText(octave))
                .font(GK.mono(12, .bold)).foregroundStyle(octave == 0 ? GK.muted : GK.warn)
                .frame(width: 60)
            octaveButtons(entry)
        }
        .listRowBackground(selected ? GK.raised : GK.panel)
        .swipeActions(edge: .trailing) {
            Button(role: .destructive) { deleting = entry } label: { Label("Eliminar", systemImage: "trash") }
        }
        .contextMenu {
            Button { model.shiftSoundOctave(entry.ref, by: 1) } label: { Label("Subir una octava", systemImage: "arrow.up") }
            Button { model.shiftSoundOctave(entry.ref, by: -1) } label: { Label("Bajar una octava", systemImage: "arrow.down") }
            Button { model.shiftSoundOctave(entry.ref, by: nil) } label: { Label("Octava original", systemImage: "arrow.uturn.backward") }
            Menu {
                Button { model.setCategory(entry.ref, nil) } label: {
                    Label("Automática (\(entry.detected))", systemImage: entry.category == entry.detected ? "checkmark" : "sparkles")
                }
                Divider()
                ForEach(SoundLibrary.categories.dropFirst(), id: \.self) { name in
                    Button { model.setCategory(entry.ref, name) } label: {
                        if entry.category == name { Label(name, systemImage: "checkmark") } else { Text(name) }
                    }
                }
            } label: { Label("Mover a categoría", systemImage: "folder") }
            Button(role: .destructive) { deleting = entry } label: { Label("Eliminar de la biblioteca", systemImage: "trash") }
        }
    }

    private var deleteTitle: String {
        guard let deleting else { return "" }
        return "¿Eliminar «\(deleting.ref.file)» de la biblioteca?"
    }

    private func handleImport(_ result: Result<[URL], Error>) {
        guard case .success(let urls) = result else { return }
        let outcome = model.importSounds(urls)
        var text = outcome.copied == 1 ? "Se importó 1 archivo." : "Se importaron \(outcome.copied) archivos."
        if outcome.duplicates == 1 { text += " 1 ya estaba en la biblioteca." }
        if outcome.duplicates > 1 { text += " \(outcome.duplicates) ya estaban en la biblioteca." }
        message = text
    }

    private func octaveText(_ octave: Int) -> String {
        octave == 0 ? "OCT 0" : octave > 0 ? "OCT +\(octave)" : "OCT \(octave)"
    }

    private func rowLabel(_ entry: SoundEntry, selected: Bool) -> some View {
        let size = ByteCountFormatter.string(fromByteCount: entry.bytes, countStyle: .file)
        let weight: Font.Weight = selected ? .bold : .regular
        let check: Color = selected ? target.color : Color(white: 0.35)
        return HStack(spacing: 12) {
            Image(systemName: selected ? "checkmark.circle.fill" : "circle").foregroundStyle(check)
            VStack(alignment: .leading, spacing: 3) {
                Text(entry.ref.name).font(GK.font(17, weight)).foregroundStyle(GK.text)
                Text(entry.source).font(GK.mono(11)).foregroundStyle(GK.muted)
            }
            Spacer()
            Text(entry.category).font(GK.font(14)).foregroundStyle(Color(white: 0.74))
                .frame(width: 80, alignment: .leading)
            Text(size).font(GK.mono(12)).foregroundStyle(GK.muted).frame(width: 76, alignment: .trailing)
        }
        .padding(.vertical, 6).contentShape(Rectangle())
    }

    private var categoryBar: some View {
        HStack(spacing: 6) {
            ForEach(SoundLibrary.categories, id: \.self) { name in
                Button { category = name } label: {
                    Text(name).font(GK.font(14, .bold))
                        .foregroundStyle(category == name ? GK.onAccent : Color(white: 0.74))
                        .padding(.horizontal, 12).frame(height: 36)
                        .background(category == name ? GK.accent : GK.raised, in: Capsule())
                }.buttonStyle(.plain)
            }
            Spacer()
        }
        .padding(.horizontal, 16).padding(.vertical, 10)
    }

    var body: some View {
        NavigationStack {
            VStack(spacing: 0) {
                categoryBar

                if model.library.isEmpty {
                    VStack(spacing: 10) {
                        Text("Todavía no hay sonidos").font(GK.font(20, .bold))
                        Text("Toca «Importar SF2» y elige tus archivos .sf2 en la app Archivos.")
                            .font(GK.font(15)).foregroundStyle(GK.muted)
                    }.frame(maxWidth: .infinity, maxHeight: .infinity)
                } else {
                    List(visible) { entry in
                        row(entry)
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
                          allowsMultipleSelection: true) { result in handleImport(result) }
            .alert(message ?? "", isPresented: Binding(get: { message != nil }, set: { if !$0 { message = nil } })) {
                Button("Aceptar") { message = nil }
            }
            .confirmationDialog(deleteTitle,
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
