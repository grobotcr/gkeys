import SwiftUI
import UniformTypeIdentifiers

/// Identifies what the sound picker is choosing for: 0-7 a channel, 8 the tonic pad.
struct SoundTarget: Identifiable {
    let id: Int
    var title: String { id == 8 ? "PAD DE TONALIDAD" : Song.stripNames[id] }
    var color: Color { id == 8 ? GK.accent : GK.strips[id] }
}

struct SoundPickerView: View {
    @EnvironmentObject private var model: PerformanceModel
    @Environment(\.dismiss) private var dismiss
    let target: SoundTarget
    @State private var category = "Todos"
    @State private var query = ""
    @State private var importing = false
    @State private var message: String? = nil

    private var current: SoundRef? {
        if target.id == 8 { return model.session.padSound }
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
                        Button {
                            model.setSound(entry.ref, at: target.id)
                            dismiss()
                        } label: {
                            HStack(spacing: 12) {
                                VStack(alignment: .leading, spacing: 3) {
                                    Text(entry.ref.name).font(GK.font(17, entry.ref == current ? .bold : .regular))
                                        .foregroundStyle(GK.text)
                                    Text(entry.source).font(GK.mono(11)).foregroundStyle(GK.muted)
                                }
                                Spacer()
                                Text(entry.category).font(GK.font(14)).foregroundStyle(Color(white: 0.74))
                                    .frame(width: 80, alignment: .leading)
                                Text(ByteCountFormatter.string(fromByteCount: entry.bytes, countStyle: .file))
                                    .font(GK.mono(12)).foregroundStyle(GK.muted).frame(width: 80, alignment: .trailing)
                                Image(systemName: entry.ref == current ? "checkmark.circle.fill" : "circle")
                                    .foregroundStyle(entry.ref == current ? target.color : Color(white: 0.35))
                            }
                            .padding(.vertical, 6).contentShape(Rectangle())
                        }
                        .buttonStyle(.plain)
                        .listRowBackground(entry.ref == current ? GK.raised : GK.panel)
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
                    let count = model.importSounds(urls)
                    message = count == 1 ? "Se importó 1 archivo." : "Se importaron \(count) archivos."
                }
            }
            .alert(message ?? "", isPresented: Binding(get: { message != nil }, set: { if !$0 { message = nil } })) {
                Button("Aceptar") { message = nil }
            }
        }
        .preferredColorScheme(.dark)
        .presentationDetents([.large])
    }
}
