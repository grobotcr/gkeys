import Foundation

enum Instrument: Int, Codable, CaseIterable, Identifiable {
    case piano = 0, electric = 1, pad = 2
    var id: Int { rawValue }
    var label: String {
        switch self {
        case .piano: "Piano cálido"
        case .electric: "Piano eléctrico"
        case .pad: "Pad atmosférico"
        }
    }
    var symbol: String {
        switch self {
        case .piano: "pianokeys"
        case .electric: "waveform"
        case .pad: "sparkles"
        }
    }
}

struct Layer: Codable, Equatable {
    var instrument: Instrument
    var volume: Double
    var lowKey: Int = 0
    var highKey: Int = 127
    var transpose: Int = 0
}

struct Song: Identifiable, Codable, Equatable {
    var id = UUID()
    var title: String
    var key: Int
    var first: Layer
    var second: Layer
    static let starter: [Song] = [
        Song(title: "Piano + ambiente", key: 0,
             first: Layer(instrument: .piano, volume: 0.85),
             second: Layer(instrument: .pad, volume: 0.32)),
        Song(title: "Momento de oración", key: 7,
             first: Layer(instrument: .electric, volume: 0.75),
             second: Layer(instrument: .pad, volume: 0.48)),
        Song(title: "Cierre / ministración", key: 2,
             first: Layer(instrument: .pad, volume: 0.65),
             second: Layer(instrument: .piano, volume: 0.64))
    ]
}

enum MIDIAction: String, Codable, Hashable, CaseIterable, Identifiable {
    case master, layerOne, layerTwo, padVolume, nextSong, previousSong, padToggle
    var id: String { rawValue }
    var label: String {
        switch self {
        case .master: "Volumen general"
        case .layerOne: "Capa 1"
        case .layerTwo: "Capa 2"
        case .padVolume: "Volumen de pad"
        case .nextSong: "Canción siguiente"
        case .previousSong: "Canción anterior"
        case .padToggle: "Activar / detener pad"
        }
    }
}

struct Session: Codable {
    var songs: [Song] = Song.starter
    var selected: UUID? = nil
    var assignments: [MIDIAction: Int] = [:]
    var master: Double = 0.8
    var padVolume: Double = 0.18
    var bufferMilliseconds: Int = 5
}

enum NoteName {
    static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
    static func label(_ value: Int) -> String { names[((value % 12) + 12) % 12] }
}
