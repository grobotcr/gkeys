import SwiftUI

/// The keyboard (C2–C7, 61 keys) with one bar per channel in use. Drag a bar's
/// ends to change that channel's range, drag its middle to move it, double-tap
/// it to cover the whole keyboard again.
struct ZoneKeyboard: View {
    @EnvironmentObject private var model: PerformanceModel
    static let lowest = 36, highest = 96
    static let keysHeight: CGFloat = 84

    private struct Zone: Identifiable { let id: Int; let low: Int; let high: Int; let name: String }
    private struct Drag { let layer: Int; let part: Int; let startNote: Int; let low: Int; let high: Int }
    @State private var drag: Drag?

    private var zones: [Zone] {
        guard let song = model.current else { return [] }
        return song.layers.enumerated().compactMap { index, layer in
            layer.sound != nil && !layer.isMuted
                ? Zone(id: index, low: layer.lowKey, high: layer.highKey, name: layer.soundName) : nil
        }
    }

    static func rowHeight(_ count: Int) -> CGFloat { count <= 4 ? 26 : max(18, 112 / CGFloat(count)) }
    /// Height of the whole panel for a number of bars.
    static func panelHeight(_ count: Int) -> CGFloat {
        CGFloat(count) * (rowHeight(count) + 4) + keysHeight + 52
    }

    var body: some View {
        let zones = zones
        VStack(spacing: 6) {
            HStack {
                GK.label("ZONAS DEL TECLADO")
                Spacer()
                Text("Arrastra las puntas de cada barra · doble toque: todo el teclado")
                    .font(GK.font(11)).foregroundStyle(GK.muted)
            }
            GeometryReader { geo in
                let width = geo.size.width
                let row = Self.rowHeight(zones.count)
                let barsHeight = CGFloat(zones.count) * (row + 4)
                ZStack(alignment: .topLeading) {
                    ForEach(Array(zones.enumerated()), id: \.element.id) { position, zone in
                        // Channel 1 sits closest to the keys.
                        let y = barsHeight - CGFloat(position + 1) * (row + 4)
                        bar(zone, width: width, height: row)
                            .offset(y: y)
                    }
                    keys(width: width)
                        .frame(width: width, height: Self.keysHeight)
                        .offset(y: barsHeight + 2)
                }
                .coordinateSpace(name: "zones")
            }
        }
        .padding(.horizontal, 12).padding(.vertical, 10)
        .background(GK.panel, in: RoundedRectangle(cornerRadius: 8))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(GK.line))
    }

    // MARK: Geometry

    private static func isWhite(_ note: Int) -> Bool { [0, 2, 4, 5, 7, 9, 11].contains(note % 12) }
    private static func whiteIndex(_ note: Int) -> Int { (lowest..<max(lowest, note)).filter(isWhite).count }
    private func left(_ note: Int, _ width: CGFloat) -> CGFloat {
        let w = width / 36
        if note <= Self.lowest { return 0 }
        return CGFloat(Self.whiteIndex(note)) * w - (Self.isWhite(note) ? 0 : w * 0.3)
    }
    private func right(_ note: Int, _ width: CGFloat) -> CGFloat {
        let w = width / 36
        if note >= Self.highest { return width }
        return CGFloat(Self.whiteIndex(note)) * w + (Self.isWhite(note) ? w : w * 0.3)
    }
    private func nearest(_ x: CGFloat, _ width: CGFloat) -> Int {
        (Self.lowest...Self.highest).min { a, b in
            abs((left(a, width) + right(a, width)) / 2 - x) < abs((left(b, width) + right(b, width)) / 2 - x)
        } ?? Self.lowest
    }

    // MARK: Bars

    private func bar(_ zone: Zone, width: CGFloat, height: CGFloat) -> some View {
        let x0 = left(max(zone.low, Self.lowest), width)
        let x1 = max(x0 + height, right(min(zone.high, Self.highest), width))
        let color = GK.strips[zone.id]
        let dimmed = drag != nil && drag?.layer != zone.id
        return ZStack {
            Capsule().fill(color.opacity(dimmed ? 0.55 : 1))
            HStack(spacing: 0) {
                handle(height)
                Spacer(minLength: 4)
                HStack(spacing: 6) {
                    chip(GK.midiName(zone.low), height)
                    if x1 - x0 > 260 {
                        Text(zone.name).font(GK.font(min(12, height * 0.5), .bold))
                            .foregroundStyle(Color(white: 0.07)).lineLimit(1)
                    }
                    chip(GK.midiName(zone.high), height)
                }
                .opacity(x1 - x0 > 110 ? 1 : 0)
                Spacer(minLength: 4)
                handle(height)
            }
        }
        .frame(width: x1 - x0, height: height)
        .contentShape(Capsule())
        .offset(x: x0)
        .gesture(
            DragGesture(minimumDistance: 1, coordinateSpace: .named("zones"))
                .onChanged { value in
                    if drag == nil {
                        let start = value.startLocation.x - x0
                        let part = start < height ? 0 : start > (x1 - x0) - height ? 2 : 1
                        drag = Drag(layer: zone.id, part: part,
                                    startNote: nearest(value.startLocation.x, width), low: zone.low, high: zone.high)
                    }
                    guard let drag else { return }
                    let note = nearest(value.location.x, width)
                    var low = drag.low, high = drag.high
                    switch drag.part {
                    case 0: low = min(note, high); if low <= Self.lowest { low = 0 }
                    case 2: high = max(note, low); if high >= Self.highest { high = 127 }
                    default:
                        let span = drag.high - drag.low
                        low = min(127 - span, max(0, drag.low + note - drag.startNote))
                        high = low + span
                    }
                    setRange(zone.id, low, high)
                }
                .onEnded { _ in drag = nil }
        )
        .simultaneousGesture(TapGesture(count: 2).onEnded { setRange(zone.id, 0, 127) })
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Zona de \(Song.stripNames[zone.id]): \(GK.midiName(zone.low)) a \(GK.midiName(zone.high))")
    }

    private func handle(_ height: CGFloat) -> some View {
        Circle().fill(Color(white: 0.1))
            .overlay(Circle().stroke(Color.white.opacity(0.9), lineWidth: 1.6))
            .frame(width: height * 0.62, height: height * 0.62)
            .frame(width: height, height: height)
    }

    private func chip(_ text: String, _ height: CGFloat) -> some View {
        Text(text).font(GK.font(min(12, height * 0.5), .bold)).foregroundStyle(.white)
            .padding(.horizontal, 5).frame(height: height - 6)
            .background(Color(white: 0.11), in: RoundedRectangle(cornerRadius: 3))
    }

    private func setRange(_ layer: Int, _ low: Int, _ high: Int) {
        guard var song = model.current else { return }
        var changed = song.layers[layer]
        guard changed.lowKey != low || changed.highKey != high else { return }
        changed.lowKey = low
        changed.highKey = high
        song.setLayer(changed, at: layer)
        model.update(song)
    }

    // MARK: Keys

    private func keys(width: CGFloat) -> some View {
        let notes = Array(Self.lowest...Self.highest)
        let shaded: (Int, Int)? = drag.flatMap { d in model.current.map { ($0.layers[d.layer].lowKey, $0.layers[d.layer].highKey) } }
        return ZStack(alignment: .topLeading) {
            ForEach(notes.filter(Self.isWhite), id: \.self) { note in
                let x = left(note, width)
                let inRange = shaded.map { note >= $0.0 && note <= $0.1 } ?? false
                Button { model.previewNote(UInt8(note)) } label: {
                    Text(note % 12 == 0 ? "C\(note / 12 - 1)" : " ")
                        .font(GK.font(9, .bold)).foregroundStyle(Color(white: 0.23))
                        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottom)
                        .padding(.bottom, 4)
                        .background(inRange ? GK.strips[drag?.layer ?? 0].opacity(0.35) : Color(white: 0.925),
                                    in: UnevenRoundedRectangle(bottomLeadingRadius: 3, bottomTrailingRadius: 3))
                }
                .buttonStyle(.plain)
                .frame(width: width / 36 - 1.5, height: Self.keysHeight)
                .offset(x: x)
            }
            ForEach(notes.filter { !Self.isWhite($0) }, id: \.self) { note in
                Button { model.previewNote(UInt8(note)) } label: {
                    UnevenRoundedRectangle(bottomLeadingRadius: 2.5, bottomTrailingRadius: 2.5).fill(GK.ground)
                }
                .buttonStyle(.plain)
                .frame(width: right(note, width) - left(note, width), height: Self.keysHeight * 0.6)
                .offset(x: left(note, width))
            }
        }
    }
}
