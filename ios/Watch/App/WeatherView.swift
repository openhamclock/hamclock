//
//  WeatherView.swift
//  HamClockWatch
//
//  The space weather and HF bands screens.
//

import SwiftUI

/// the space weather or the HF bands screen
struct WeatherView: View {
    let bands: Bool
    @EnvironmentObject private var model: WatchModel

    var body: some View {
        Group {
            if let w = model.weather {
                VStack(spacing: 4) {
                    if bands { BandTable(bands: w.bands ?? []) } else { SpaceWeatherTable(w: w) }
                    // HamQSL's data is used with permission, with credit: see hamqsl.cpp
                    Text((bands ? "HamQSL N0NBH, " : "") + w.date.formatted(.relative(presentation: .named)))
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
                .lineLimit(1)
                .minimumScaleFactor(0.6)
            } else {
                VStack(spacing: 8) {
                    Text(model.downloading ? "Getting space weather…" : "Could not get space weather. Check the connection.")
                        .font(.footnote)
                        .multilineTextAlignment(.center)
                    Button("Try Again", action: model.refresh)
                }
            }
        }
        .navigationTitle(bands ? "HF Bands" : "Space Wx")
    }
}

private struct SpaceWeatherTable: View {
    let w: SpaceWeather

    var body: some View {
        HStack {
            value("Solar Flux", w.flux.map { String(Int($0.rounded())) }, .yellow)
            value("Sunspots", w.sunspots.map { String(Int($0.rounded())) }, .cyan)
        }
        HStack {
            value("Kp", w.kp.map { String(format: "%.1f", $0) }, color(w.kp, 4, 5))
            value("X-Ray", w.xrayClass, color(w.xray, 1e-5, 1e-4))
        }
        Text(w.storms ?? "–").font(.footnote.bold()).accessibilityLabel("Storm levels \(w.storms ?? "unknown")")
        if let next = w.kpForecast {
            Text("Kp up to \(String(format: "%.1f", next)) in a day").font(.caption2)
                .foregroundStyle(color(next, 4, 5))
        }
    }

    private func value(_ name: String, _ text: String?, _ color: Color) -> some View {
        VStack(spacing: 0) {
            Text(name).font(.caption2).foregroundStyle(.secondary)
            Text(text ?? "–").font(.title2.bold().monospacedDigit()).foregroundStyle(text == nil ? .secondary : color)
        }
        .frame(maxWidth: .infinity)
        .accessibilityElement(children: .combine)
    }

    /// green, or worse
    private func color(_ value: Double?, _ yellow: Double, _ red: Double) -> Color {
        guard let value = value else { return .secondary }
        return value >= red ? .red : value >= yellow ? .yellow : .green
    }
}

private struct BandTable: View {
    let bands: [SpaceWeather.Band]

    var body: some View {
        Grid(horizontalSpacing: 4, verticalSpacing: 4) {
            GridRow {
                Text("")
                Image(systemName: "sun.max.fill").foregroundStyle(.yellow).accessibilityLabel("Day")
                Image(systemName: "moon.fill").foregroundStyle(.gray).accessibilityLabel("Night")
            }
            .font(.caption)
            ForEach(["80-40", "30-20", "17-15", "12-10"], id: \.self) { name in
                let band = bands.first { $0.name == name }
                GridRow {
                    Text(name).foregroundStyle(.secondary)
                    cell(band?.day)
                    cell(band?.night)
                }
                .font(.footnote.bold())
                .accessibilityElement(children: .combine)
            }
        }
    }

    private func cell(_ rating: String?) -> some View {
        let colors: [String: Color] = ["Good": .green, "Fair": .yellow, "Poor": .red]
        return Text(rating ?? "–")
            .foregroundStyle(.black)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(RoundedRectangle(cornerRadius: 4).fill(rating.flatMap { colors[$0] } ?? .gray))
    }
}
