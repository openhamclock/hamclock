//
//  Spots.swift
//  HamClockWatch
//
//  Who is on the air from a park, summit or island, and how far signals from here get, from the same data
//  as HamClock's On The Air and Live Spots panes (ontheair.cpp, pskreporter.cpp).
//

import Foundation

struct Activation: Identifiable {
    let call, mode, reference, program: String
    let megahertz: Double
    let time: Date

    /// without the frequency: spotters differ a little, and only the newest counts
    var id: String { "\(call) \(reference) \(program)" }

    /// newest first
    static func download() async throws -> [Activation] {
        // the other two are extras, as in HamClock
        async let more = try? HamClockServer.text("ONTA/iota_spots.txt")
        async let evenMore = try? HamClockServer.text("ONTA/xonta_spots.txt")
        let main = try await HamClockServer.text("ONTA/onta.txt")
        return parse([main, await more ?? "", await evenMore ?? ""].joined(separator: "\n"))
    }

    /// call,Hz,unix,mode,grid,lat,lng,park,org. The mode may be empty
    static func parse(_ text: String) -> [Activation] {
        var seen = Set<String>()
        return text.split(whereSeparator: \.isNewline).compactMap { line in
            let f = line.split(separator: ",", omittingEmptySubsequences: false).map(String.init)
            guard f.count == 9, !line.hasPrefix("#"), let hertz = Double(f[1]), let unix = Double(f[2]) else { return nil }
            return Activation(call: f[0], mode: f[3], reference: f[7], program: f[8], megahertz: hertz / 1e6,
                              time: Date(timeIntervalSince1970: unix))
        }
        .sorted { $0.time > $1.time }
        .filter { seen.insert($0.id).inserted }
    }
}

/// the stations that heard this grid square on one band
struct BandSpots: Identifiable, Equatable {
    /// such as "20"
    let band: String
    var count = 0
    /// to the farthest, km
    var farthest = 0.0

    var id: String { band }

    /// HamClock's default: PSK Reporter, sent from this grid square, in the last half hour
    static func download(latitude: Double, longitude: Double) async throws -> [BandSpots] {
        let page = "fetchPSKReporter.pl?ofgrid=\(grid(latitude, longitude))&maxage=1800"
        return parse(try await HamClockServer.text(page), latitude: latitude, longitude: longitude)
    }

    /// unix,tx grid,tx call,rx grid,rx call,mode,Hz,snr. Returns the bands with spots, busiest first
    static func parse(_ text: String, latitude: Double, longitude: Double) -> [BandSpots] {
        var found = bands.map { BandSpots(band: $0.name) }
        for line in text.split(whereSeparator: \.isNewline) {
            let f = line.split(separator: ",", omittingEmptySubsequences: false).map(String.init)
            guard f.count == 8, let hertz = Double(f[6]), let there = center(f[3]),
                  let i = bands.firstIndex(where: { $0.kilohertz.contains(hertz / 1000) }) else { continue }
            found[i].count += 1
            found[i].farthest = max(found[i].farthest, distance(latitude, longitude, there.latitude, there.longitude))
        }
        return found.filter { $0.count > 0 }.sorted { $0.count > $1.count }
    }

    private static let bands: [(name: String, kilohertz: ClosedRange<Double>)] = [
        ("160", 1800...2000), ("80", 3500...4000), ("60", 5250...5450), ("40", 7000...7300), ("30", 10100...10150),
        ("20", 14000...14350), ("17", 18068...18168), ("15", 21000...21450), ("12", 24890...24990),
        ("10", 28000...29700), ("6", 50000...54000), ("2", 144000...148000)]

    /// the first four characters of the Maidenhead grid square, such as DN40
    static func grid(_ latitude: Double, _ longitude: Double) -> String {
        let x = min(max(longitude + 180, 0), 359.999), y = min(max(latitude + 90, 0), 179.999)
        let letters = Array("ABCDEFGHIJKLMNOPQR")
        return "\(letters[Int(x / 20)])\(letters[Int(y / 10)])\(Int(x / 2) % 10)\(Int(y) % 10)"
    }

    private static func center(_ grid: String) -> (latitude: Double, longitude: Double)? {
        let c = grid.uppercased().utf8.map { Double($0) }
        guard c.count >= 4, (65...82).contains(c[0]), (65...82).contains(c[1]), (48...57).contains(c[2]),
              (48...57).contains(c[3]) else { return nil }
        return ((c[1] - 65) * 10 + c[3] - 48 - 90 + 0.5, (c[0] - 65) * 20 + (c[2] - 48) * 2 - 180 + 1)
    }

    /// km
    private static func distance(_ lat1: Double, _ lng1: Double, _ lat2: Double, _ lng2: Double) -> Double {
        let r = Double.pi / 180
        let a = pow(sin((lat2 - lat1) * r / 2), 2) + cos(lat1 * r) * cos(lat2 * r) * pow(sin((lng2 - lng1) * r / 2), 2)
        return 2 * 6371 * asin(min(1, sqrt(a)))
    }
}
