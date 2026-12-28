//
//  Passes.swift
//  HamClock
//
//  Satellite positions and passes (hc_passes.h), and the data that the watch app shares with its
//  watch face widget.
//

import Foundation

struct Place: Equatable {
    var latitude, longitude: Double
}

struct Pass: Identifiable, Equatable {
    let satellite: Satellite
    /// nil if it has been up for a day or more, or stays up
    let rise, set: Date?
    let peak: Date
    let riseAzimuth, setAzimuth, peakElevation: Double

    var id: String { "\(satellite.name) \(peak.timeIntervalSince1970)" }

    func isUp(_ now: Date) -> Bool { (rise ?? .distantPast) <= now && now < (set ?? .distantFuture) }
}

extension Satellite {
    /// a warning if the orbit is so old that its passes may be minutes off. The server has some like that.
    func oldOrbit(_ now: Date) -> String? {
        let days = (now.timeIntervalSince1970 - hc_sat_epoch(line1, line2)) / 86400
        return days > 7 ? "Orbit is \(Int(days)) days old" : nil
    }

    func look(from place: Place, at time: Date) -> HcLook {
        hc_sat_look(line1, line2, place.latitude, place.longitude, time.timeIntervalSince1970)
    }

    /// passes that end after start and begin within the given days
    func passes(over place: Place, from start: Date, days: Double) -> [Pass] {
        var found: [Pass] = []
        var from = start.timeIntervalSince1970
        let end = from + days * 86400
        var p = HcPass()
        while from < end, hc_sat_next_pass(line1, line2, place.latitude, place.longitude, from,
                                           (end - from) / 86400, &p) {
            found.append(Pass(satellite: self,
                              rise: p.rises ? Date(timeIntervalSince1970: p.rise) : nil,
                              set: p.sets ? Date(timeIntervalSince1970: p.set) : nil,
                              peak: Date(timeIntervalSince1970: p.peak),
                              riseAzimuth: p.rise_az, setAzimuth: p.set_az, peakElevation: p.peak_el))
            guard p.sets else { break }
            from = p.set + 60
        }
        return found
    }
}

/// What the watch app knows, also readable by the widget
enum WatchStore {
    static let defaults = UserDefaults(
        suiteName: Bundle.main.object(forInfoDictionaryKey: "HCAppGroup") as? String) ?? .standard

    /// the watch's own location, else HamClock's home location on the iPhone
    static var place: Place? {
        ownPlace ?? WatchSettings(defaults).home.map { Place(latitude: $0[0], longitude: $0[1]) }
    }

    /// the watch's last location
    static var ownPlace: Place? {
        get {
            guard defaults.object(forKey: "latitude") != nil else { return nil }
            return Place(latitude: defaults.double(forKey: "latitude"),
                         longitude: defaults.double(forKey: "longitude"))
        }
        set {
            defaults.set(newValue?.latitude, forKey: "latitude")
            defaults.set(newValue?.longitude, forKey: "longitude")
        }
    }

    /// the last space weather downloaded
    static var weather: SpaceWeather? {
        defaults.data(forKey: "weather").flatMap { try? JSONDecoder().decode(SpaceWeather.self, from: $0) }
    }

    /// Get new space weather if this is 10 minutes old, as often as HamClock gets the X-ray level.
    /// The old one stays if that fails.
    static func refreshWeather() async {
        if let weather = weather, abs(weather.date.timeIntervalSinceNow) < 600 { return }
        let new = await SpaceWeather.download()
        guard !new.isEmpty else { return }
        defaults.set(try? JSONEncoder().encode(new), forKey: "weather")
    }

    /// when the orbits were downloaded
    static var orbitsDate: Date? { defaults.object(forKey: "orbits_date") as? Date }

    /// the chosen satellites that are in the list
    static var satellites: [Satellite] {
        let all = Satellite.parse(defaults.string(forKey: "orbits") ?? "")
        return WatchSettings(defaults).satellites.compactMap { name in all.first { $0.name == name } }
    }

    /// Get new orbits if these are half a day old. The old ones stay if that fails.
    static func refreshOrbits() async {
        if let date = orbitsDate, abs(date.timeIntervalSinceNow) < 12 * 3600 { return }
        guard let text = try? await Satellite.download() else { return }
        defaults.set(text, forKey: "orbits")
        defaults.set(Date(), forKey: "orbits_date")
    }

    /// of all the chosen satellites, for the next day, soonest first
    static func passes(from now: Date) -> [Pass] {
        guard let place = place else { return [] }
        return satellites.flatMap { $0.passes(over: place, from: now, days: 1) }
            .sorted { ($0.rise ?? .distantPast) < ($1.rise ?? .distantPast) }
    }
}

/// as HamClock shows it: 4:05, or 2h05 from an hour up
func countdown(_ seconds: TimeInterval) -> String {
    let s = max(0, Int(seconds.rounded()))
    return s >= 3600 ? String(format: "%dh%02d", s / 3600, s / 60 % 60) : String(format: "%d:%02d", s / 60, s % 60)
}

func compass(_ azimuth: Double) -> String {
    ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][Int((azimuth / 45).rounded()) % 8]
}
