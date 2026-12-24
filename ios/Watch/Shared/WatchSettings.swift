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

    init(_ saved: UserDefaults) {
        read { saved.stringArray(forKey: $0) }
    }

    init(context: [String: Any]) {
        read { context[$0] as? [String] }
    }

    /// for WCSession
    var context: [String: Any] {
        ["watch_satellites": satellites, "watch_screens": screens.map(\.rawValue)]
    }

    func save(to defaults: UserDefaults) {
        for (key, value) in context { defaults.set(value, forKey: key) }
    }

    private mutating func read(_ list: (String) -> [String]?) {
        if let names = list("watch_satellites"), !names.isEmpty { satellites = names }
        let known = (list("watch_screens") ?? []).compactMap(WatchScreen.init)
        if !known.isEmpty { screens = known }
    }
}

enum HamClockServer {
    // shortcut: always the default server, the iPhone's Backend Server setting is ignored, because watchOS
    // wants HTTPS and other servers may not have it. Change it if someone needs their own server here.
    private static let pages = URL(string: "https://ohb.hamclock.app/ham/HamClock/")!

    static func text(_ page: String) async throws -> String {
        guard let url = URL(string: page, relativeTo: pages) else { throw URLError(.badURL) }
        let (data, response) = try await URLSession.shared.data(from: url)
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
