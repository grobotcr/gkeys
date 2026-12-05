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
    var insertReverb: Double? = nil
    /// A preset from one of the user's SF2 files; nil means the built-in instrument.
    var sound: SoundRef? = nil
    var soundName: String { sound?.name ?? "Sin sonido" }
    /// Three audio effect slots and one MIDI effect slot (optional for older sessions).
    var effects: [EffectSlot]? = nil
    var midiEffect: MIDIEffectSlot? = nil
    var fx: [EffectSlot] {
        // The single channel reverb of version 0.15 becomes the first effect.
        if effects == nil, let amount = insertReverb, amount > 0 {
            return [EffectSlot(type: .hall, isOn: true, mix: amount), EffectSlot(), EffectSlot()]
        }
        let saved = effects ?? []
        return (0..<3).map { $0 < saved.count ? saved[$0] : EffectSlot() }
    }
    var midiFx: MIDIEffectSlot { midiEffect ?? MIDIEffectSlot() }
}

enum EffectType: String, Codable, CaseIterable, Identifiable {
    case none, chorus, delay, hall, space, shimmer, bitcrusher
    var id: String { rawValue }
    var label: String {
        switch self {
        case .none: "Vacío"
        case .chorus: "Chorus"
        case .delay: "Delay"
        case .hall: "Reverb Sala"
        case .space: "Reverb Espacial"
        case .shimmer: "Shimmer"
        case .bitcrusher: "Bitcrusher"
        }
    }
    /// Fits a channel strip next to the knob.
    var shortLabel: String {
        switch self {
        case .hall: "Sala"
        case .space: "Espacio"
        case .bitcrusher: "Crusher"
        default: label
        }
    }
    var defaultMix: Double {
        switch self {
        case .chorus: 0.5
        case .delay: 0.3
        case .hall: 0.35
        case .space: 0.45
        case .shimmer: 0.4
        case .bitcrusher: 0.5
        case .none: 0
        }
    }
}

struct EffectSlot: Codable, Equatable {
    var type: EffectType = .none
    var isOn: Bool = true
    var mix: Double = 0.35
}

enum MIDIEffectType: String, Codable, CaseIterable, Identifiable {
    case none, octaveUp, octaveDown, easyChord, arpeggiator
    var id: String { rawValue }
    var label: String {
        switch self {
        case .none: "Vacío"
        case .octaveUp: "Octava arriba"
        case .octaveDown: "Octava abajo"
        case .easyChord: "Acorde fácil"
        case .arpeggiator: "Arpegiador"
        }
    }
}

struct MIDIEffectSlot: Codable, Equatable {
    var type: MIDIEffectType = .none
    var isOn: Bool = true
}

struct Song: Identifiable, Codable, Equatable {
    var id = UUID()
    var title: String
    var key: Int
    var first: Layer
    var second: Layer
    var extraLayers: [Layer]? = nil
    var notes: String? = nil
    var octave: Int? = nil
    var transpose: Int? = nil
    /// Beats per minute for the delay and the arpeggiator.
    var tempo: Int? = nil
    var bpm: Int { tempo ?? 72 }
    var octaveShift: Int { octave ?? 0 }
    var transposeShift: Int { transpose ?? 0 }
    /// Semitones added to every played note.
    var noteShift: Int { octaveShift * 12 + transposeShift }
    static let stripCategories = ["Pianos", "Pads", "Pianos", "Pads", "Pads", "Pads", "Synth", "Synth"]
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
    case octaveDown, octaveUp, transposeDown, transposeUp
    case panic, reverb, brightness
    case muteOne, muteTwo, muteThree, muteFour, muteFive, muteSix, muteSeven, muteEight
    case ignore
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
    var muteIndex: Int? {
        switch self {
        case .muteOne: 0
        case .muteTwo: 1
        case .muteThree: 2
        case .muteFour: 3
        case .muteFive: 4
        case .muteSix: 5
        case .muteSeven: 6
        case .muteEight: 7
        default: nil
        }
    }
    /// Faders and knobs use the value; everything else acts once per press.
    var isContinuous: Bool { layerIndex != nil || [.master, .padVolume, .reverb, .brightness].contains(self) }
    var group: String {
        if layerIndex != nil { return "Volumen de cada canal" }
        if muteIndex != nil { return "Activar / apagar canal" }
        switch self {
        case .master, .padVolume, .reverb, .brightness: return "Volumen y efectos"
        case .ignore: return "Ignorados"
        default: return "Botones"
        }
    }
    var label: String {
        if let i = layerIndex { return "Volumen \(Song.stripNames[i])" }
        if let i = muteIndex { return "Activar / apagar \(Song.stripNames[i])" }
        switch self {
        case .master: return "Volumen general"
        case .padVolume: return "Volumen del pad de tonalidad"
        case .reverb: return "Reverb"
        case .brightness: return "Brillo"
        case .nextSong: return "Canción siguiente"
        case .previousSong: return "Canción anterior"
        case .padToggle: return "Activar / detener pad de tonalidad"
        case .octaveDown: return "Bajar octava"
        case .octaveUp: return "Subir octava"
        case .transposeDown: return "Transponer -1"
        case .transposeUp: return "Transponer +1"
        case .panic: return "Pánico (cortar todo)"
        case .ignore: return "Ignorar (no hace nada)"
        default: return rawValue
        }
    }
}

/// One control of the MIDI keyboard tied to an action. channel -1 means any channel.
struct MIDIBinding: Codable, Hashable, Identifiable {
    var kind: String   // "cc" or "note"
    var channel: Int
    var number: Int
    var action: MIDIAction
    var id: String { "\(kind)-\(channel)-\(number)" }
    var controlLabel: String {
        let control = kind == "cc" ? "CC \(number)" : "Nota \(NoteName.label(number))\(number / 12 - 1)"
        return channel < 0 ? control : "\(control) · canal \(channel + 1)"
    }
    func matches(kind: String, channel: Int, number: Int) -> Bool {
        self.kind == kind && self.number == number && (self.channel < 0 || self.channel == channel)
    }
}

/// A message from the keyboard, shown in the MIDI monitor and used for learning.
struct MIDIEventInfo: Equatable {
    var kind: String
    var channel: Int
    var number: Int
    var value: Int
    var label: String {
        let control = kind == "cc" ? "CC \(number) = \(value)" : "Nota \(NoteName.label(number))\(number / 12 - 1) (\(number))"
        return "\(control) · canal \(channel + 1)"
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
    var padSound: SoundRef? = nil
    var bindings: [MIDIBinding]? = nil
    var keyboardChannel: Int? = nil      // nil: every channel plays the piano (except percussion)
    var drumSound: SoundRef? = nil
    var drumChannel: Int? = nil          // 0-based; default 9 = channel 10
    var drumVolume: Double? = nil
    var soundOctaves: [String: Int]? = nil
    var hiddenSounds: [String]? = nil
    /// Categories chosen by hand in the library, by sound key.
    var soundCategories: [String: String]? = nil
    var percussionChannel: Int { drumChannel ?? 9 }
}

enum NoteName {
    static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
    static func label(_ value: Int) -> String { names[((value % 12) + 12) % 12] }
}
