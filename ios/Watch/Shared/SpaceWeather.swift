//
//  SpaceWeather.swift
//  HamClockWatch
//
//  What HamClock shows in its space weather and HF Bands panes, from the same files (spacewx.cpp, hamqsl.cpp).
//

import Foundation

struct SpaceWeather: Codable, Equatable {
    /// nil if the server didn't have it
    var flux, sunspots, kp, kpForecast: Double?
    /// W/m2, 1 to 8 angstrom
    var xray: Double?
    /// NOAA's storm levels now, such as "R0 S0 G1"
    var storms: String?
    /// nil if not all there
    var bands: [Band]?
    var date = Date()

    struct Band: Codable, Equatable {
        let name, day, night: String        // "80-40", then Good, Fair or Poor
    }

    static func download() async -> SpaceWeather {
        async let flux = lines("solar-flux/solarflux-99.txt")
        async let sunspots = lines("ssn/ssn-31.txt")
        async let kp = lines("geomag/kindex.txt")
        async let xray = lines("xray/xray.txt")
        async let storms = lines("NOAASpaceWX/noaaswx.txt")
        async let hamqsl = lines("hamqsl/hamqsl-cond.csv")
        return await SpaceWeather(flux: flux, sunspots: sunspots, kp: kp, xray: xray, storms: storms, hamqsl: hamqsl)
    }

    /// from the lines of each file
    init(flux: [String], sunspots: [String], kp: [String], xray: [String], storms: [String], hamqsl: [String]) {
        // 99 values, three a day; the last 9 are predictions
        let f = flux.compactMap(Double.init)
        if f.count == 99 { self.flux = f[89] }
        // year month day number
        self.sunspots = sunspots.last?.split(separator: " ").last.flatMap { Double($0) }
        // 72 values, eight a day; the last 16 are predictions. HamClock ignores those outside 0 to 9, too
        let k = kp.compactMap(Double.init)
        if k.count == 72 {
            self.kp = k[...55].last { (0...9).contains($0) }
            kpForecast = k[56..<64].filter { (0...9).contains($0) }.max()
        }
        // date, time, ..., short, long; -1e5 if missing
        self.xray = xray.last { $0.hasPrefix("2") }?.split(separator: " ").last.flatMap { Double($0) }
            .flatMap { $0 > 0 ? $0 : nil }
        // a line each for R, S and G: now and three days of predictions
        let s = storms.map { $0.split(separator: " ") }.filter { $0.count == 5 }
        if s.count == 3 { self.storms = s.map { "\($0[0])\($0[1])" }.joined(separator: " ") }
        // such as "HF,80m-40m,day,Fair"
        let h = hamqsl.map { $0.components(separatedBy: ",") }.filter { $0.count == 4 && $0[0] == "HF" }
        let bands = h.filter { $0[2] == "day" }.compactMap { day -> Band? in
            guard let night = h.first(where: { $0[1] == day[1] && $0[2] == "night" }) else { return nil }
            return Band(name: day[1].replacingOccurrences(of: "m", with: ""), day: day[3], night: night[3])
        }
        if bands.count == 4 { self.bands = bands }
    }

    var isEmpty: Bool {
        flux == nil && sunspots == nil && kp == nil && xray == nil && storms == nil && bands == nil
    }

    /// such as C2.4, as xrayLevel() in wifi.cpp
    var xrayClass: String? {
        guard let xray = xray else { return nil }
        guard xray >= 1e-8 else { return "A0.0" }
        let power = min(-4, Int(floor(log10(xray))))
        return String(format: "%@%.1f", ["A", "B", "C", "M", "X"][8 + power], xray * pow(10, Double(-power)))
    }

    private static func lines(_ page: String) async -> [String] {
        let text = (try? await HamClockServer.text(page)) ?? ""
        return text.split(whereSeparator: \.isNewline).map { $0.trimmingCharacters(in: .whitespaces) }
    }
}
