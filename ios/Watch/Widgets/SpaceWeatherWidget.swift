//
//  SpaceWeatherWidget.swift
//  HamClockWatchWidgets
//
//  Solar flux, Kp and the X-ray level on the watch face, from the same files as the Space Weather screen.
//

import SwiftUI
import WidgetKit

struct SpaceWeatherWidget: Widget {
    var body: some WidgetConfiguration {
        StaticConfiguration(kind: "SpaceWeather", provider: SpaceWeatherProvider()) { entry in
            SpaceWeatherWidgetView(weather: entry.weather).containerBackground(.black, for: .widget)
        }
        .configurationDisplayName("Space Weather")
        .description("Solar flux, the Kp index and the X-ray level.")
        .supportedFamilies([.accessoryCircular, .accessoryRectangular, .accessoryInline, .accessoryCorner])
    }
}

struct SpaceWeatherEntry: TimelineEntry {
    let date: Date
    /// nil until it has been downloaded once
    let weather: SpaceWeather?
}

struct SpaceWeatherProvider: TimelineProvider {
    func placeholder(in context: Context) -> SpaceWeatherEntry { SpaceWeatherEntry(date: .now, weather: nil) }

    func getSnapshot(in context: Context, completion: @escaping (SpaceWeatherEntry) -> Void) {
        completion(SpaceWeatherEntry(date: .now, weather: WatchStore.weather))
    }

    func getTimeline(in context: Context, completion: @escaping (Timeline<SpaceWeatherEntry>) -> Void) {
        Task {
            await WatchStore.refreshWeather()
            let now = Date()
            // Kp is new every 3 hours and the flux once a day; the X-ray level changes more often
            completion(Timeline(entries: [SpaceWeatherEntry(date: now, weather: WatchStore.weather)],
                                policy: .after(now + 30 * 60)))
        }
    }
}

struct SpaceWeatherWidgetView: View {
    let weather: SpaceWeather?
    @Environment(\.widgetFamily) private var family

    var body: some View {
        if let w = weather {
            let flux = w.flux.map { String(Int($0.rounded())) } ?? "–"
            let kp = w.kp.map { String(format: "%.1f", $0) } ?? "–"
            let xray = w.xrayClass ?? "–"
            switch family {
            case .accessoryInline:
                Text("SFI \(flux)  Kp \(kp)  \(xray)")
            case .accessoryCorner:
                Text(kp).font(.title3.bold().monospacedDigit())
                    .widgetLabel { Text("Kp, SFI \(flux) \(xray)") }
            case .accessoryRectangular:
                VStack(alignment: .leading) {
                    HStack {
                        Text("Space Wx").font(.headline).widgetAccentable()
                        Spacer()
                        Text(w.storms ?? "").font(.caption2)
                    }
                    Text("SFI \(flux)  Kp \(kp)")
                    Text("X-Ray \(xray)")
                }
                .monospacedDigit()
                .frame(maxWidth: .infinity, alignment: .leading)
            default:
                Gauge(value: min(max(w.kp ?? 0, 0), 9), in: 0...9) {
                    Text("Kp")
                } currentValueLabel: {
                    Text(kp).monospacedDigit()
                }
                .gaugeStyle(.accessoryCircular)
                .tint(Gradient(colors: [.green, .yellow, .red]))
            }
        } else {
            Text("Open HamClock")
        }
    }
}
