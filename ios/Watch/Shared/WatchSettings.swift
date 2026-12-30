//
//  WatchSettings.swift
//  HamClock
//
//  What the watch shows, chosen on the iPhone, and the satellites to choose from. Built into the iPhone
//  app, the watch app and its watch face widget.
//

import Foundation

enum WatchScreen: String, CaseIterable, Identifiable {
    case scope, passes, spaceWeather, bands, onTheAir, liveSpots

    var id: String { rawValue }
    var title: String {
        switch self {
        case .scope: return "Satellite Scope"
        case .passes: return "Next Passes"
        case .spaceWeather: return "Space Weather"
        case .bands: return "HF Band Conditions"
        case .onTheAir: return "On The Air"
        case .liveSpots: return "Live Spots"
        }
    }
}

struct WatchSettings: Equatable {
    /// names as in the satellite list
    var satellites = ["ISS", "SO-50", "RS-44"]
    /// in the order shown
    var screens = WatchScreen.allCases
    /// HamClock's home location (DE) on the iPhone, [latitude, longitude]: for when the watch has no location
    var home: [Double]?

    init(_ saved: UserDefaults) {
        read(saved.object(forKey:))
    }

    init(context: [String: Any]) {
        read { context[$0] }
    }

    /// for WCSession
    var context: [String: Any] {
        var c: [String: Any] = ["watch_satellites": satellites, "watch_screens": screens.map(\.rawValue)]
        if let home = home { c["watch_home"] = home }
        return c
    }

    func save(to defaults: UserDefaults) {
        for (key, value) in context { defaults.set(value, forKey: key) }
    }

    private mutating func read(_ value: (String) -> Any?) {
        if let names = value("watch_satellites") as? [String], !names.isEmpty { satellites = names }
        let known = (value("watch_screens") as? [String] ?? []).compactMap(WatchScreen.init)
        if !known.isEmpty { screens = known }
        if let ll = value("watch_home") as? [Double], ll.count == 2, abs(ll[0]) <= 90, abs(ll[1]) <= 180 { home = ll }
    }

    /// [latitude, longitude] from HamClock's get_de.txt, which has lines like "DE_lat        40.76 deg"
    static func home(fromDE text: String) -> [Double]? {
        var values: [String: Double] = [:]
        for line in text.split(whereSeparator: \.isNewline) {
            let words = line.split(separator: " ")
            if words.count >= 2, let value = Double(words[1]) { values[String(words[0])] = value }
        }
        guard let lat = values["DE_lat"], let lng = values["DE_lng"], abs(lat) <= 90, abs(lng) <= 180 else { return nil }
        return [lat, lng]
    }
}

enum HamClockServer {
    // shortcut: always the default server, the iPhone's Backend Server setting is ignored, because watchOS
    // wants HTTPS and other servers may not have it. Change it if someone needs their own server here.
    private static let pages = URL(string: "https://ohb.hamclock.app/ham/HamClock/")!
    // Set from ESPHamClock/version.cpp via HC_VERSION build setting (see ios/project.yml).
    private static let hcVersion = Bundle.main.infoDictionary?["HCVersion"] as? String ?? "dev"
    private static let startedAt = Date()
#if os(watchOS)
    private static let installId: UInt32 = {
        let key = "watch_install_id"
        // Share the app group with the widget extension so one watch counts as one install.
        let defaults = UserDefaults(
            suiteName: Bundle.main.object(forInfoDictionaryKey: "HCAppGroup") as? String) ?? .standard
        if let saved = (defaults.object(forKey: key) as? NSNumber)?.uint32Value,
           saved > 0, saved < UInt32.max {
            return saved
        }
        let id = UInt32.random(in: 1..<UInt32.max)
        defaults.set(NSNumber(value: id), forKey: key)
        return id
    }()
#endif

    private static func userAgent() -> String {
        let up = Int(max(0, Date().timeIntervalSince(startedAt)))
#if os(watchOS)
        return "HamClock-watchos/\(hcVersion) (id \(installId) up \(up)) crc 1"
#else
        return "HamClock-ios/\(hcVersion) (up \(up)) crc 1"
#endif
    }

    static func text(_ page: String) async throws -> String {
        guard let url = URL(string: page, relativeTo: pages) else { throw URLError(.badURL) }
        var request = URLRequest(url: url)
        request.setValue(userAgent(), forHTTPHeaderField: "User-Agent")
        let (data, response) = try await URLSession.shared.data(for: request)
        guard (response as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return String(decoding: data, as: UTF8.self)
    }
}

struct Satellite: Equatable {
    let name, line1, line2: String

    /// the satellite list, as HamClock's engine gets it: for each a name and the two lines of its orbit
    static func download() async throws -> String {
        let text = try await HamClockServer.text("esats/esats.txt")
        guard !parse(text).isEmpty else { throw URLError(.cannotParseResponse) }
        return text
    }

    static func parse(_ text: String) -> [Satellite] {
        let lines = text.split(whereSeparator: \.isNewline).map(String.init)
        var found: [Satellite] = []
        for i in lines.indices.dropLast(2)
        where lines[i + 1].hasPrefix("1 ") && lines[i + 2].hasPrefix("2 ")
            && lines[i + 1].utf8.count >= 68 && lines[i + 2].utf8.count >= 68 {
            found.append(Satellite(name: lines[i].trimmingCharacters(in: .whitespaces),
                                   line1: lines[i + 1], line2: lines[i + 2]))
        }
        return found
    }
}
