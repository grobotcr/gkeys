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
    // Optional so that sessions saved by the first iPad release remain readable.
    var muted: Bool? = nil
    var isMuted: Bool { muted == true }
}

struct Song: Identifiable, Codable, Equatable {
    var id = UUID()
    var title: String
    var key: Int
    var first: Layer
    var second: Layer
    var extraLayers: [Layer]? = nil
    var notes: String? = nil
    static let stripNames = ["PIANO", "PAD", "PIANO 2", "B. PAD", "SHIMMER", "H. PAD", "ARP", "LEAD"]
    static let extraDefaults: [Layer] = [
        Layer(instrument: .piano, volume: 0), Layer(instrument: .pad, volume: 0),
        Layer(instrument: .pad, volume: 0), Layer(instrument: .pad, volume: 0),
        Layer(instrument: .electric, volume: 0), Layer(instrument: .electric, volume: 0)
    ]
    var layers: [Layer] {
        [first, second] + (0..<6).map { index in
            let extras = extraLayers ?? []
            return index < extras.count ? extras[index] : Self.extraDefaults[index]
        }
    }
    mutating func setLayer(_ layer: Layer, at index: Int) {
        guard (0..<8).contains(index) else { return }
        if index == 0 { first = layer }
        else if index == 1 { second = layer }
        else {
            var extras = Array(layers.dropFirst(2))
            extras[index - 2] = layer
            extraLayers = extras
        }
    }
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
    case master, layerOne, layerTwo, layerThree, layerFour, layerFive, layerSix, layerSeven, layerEight
    case padVolume, nextSong, previousSong, padToggle
    var id: String { rawValue }
    var layerIndex: Int? {
        switch self {
        case .layerOne: 0
        case .layerTwo: 1
        case .layerThree: 2
        case .layerFour: 3
        case .layerFive: 4
        case .layerSix: 5
        case .layerSeven: 6
        case .layerEight: 7
        default: nil
        }
    }
    var label: String {
        switch self {
        case .master: "Volumen general"
        case .layerOne, .layerTwo, .layerThree, .layerFour, .layerFive, .layerSix, .layerSeven, .layerEight:
            "Capa \((layerIndex ?? 0) + 1) · \(Song.stripNames[layerIndex ?? 0])"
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
    var reverbAmount: Double? = nil
    var cutoffHz: Double? = nil
}

enum NoteName {
    static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
    static func label(_ value: Int) -> String { names[((value % 12) + 12) % 12] }
}
