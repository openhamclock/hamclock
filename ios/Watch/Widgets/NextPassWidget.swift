//
//  NextPassWidget.swift
//  HamClockWatchWidgets
//
//  The next satellite pass on the watch face, and the widgets' entry point.
//

import SwiftUI
import WidgetKit

@main
struct HamClockWidgets: WidgetBundle {
    var body: some Widget {
        NextPassWidget()
        SpaceWeatherWidget()        // SpaceWeatherWidget.swift
    }
}

struct NextPassWidget: Widget {
    var body: some WidgetConfiguration {
        StaticConfiguration(kind: "NextPass", provider: NextPassProvider()) { entry in
            NextPassView(entry: entry).containerBackground(.black, for: .widget)
        }
        .configurationDisplayName("Next Pass")
        .description("The next pass of the satellites you chose.")
        .supportedFamilies([.accessoryCircular, .accessoryRectangular, .accessoryInline, .accessoryCorner])
    }
}

struct NextPassEntry: TimelineEntry {
    let date: Date
    /// the one under way or else the next; nil if there is none, or the watch app hasn't been opened yet
    let pass: Pass?
}

struct NextPassProvider: TimelineProvider {
    func placeholder(in context: Context) -> NextPassEntry { NextPassEntry(date: .now, pass: nil) }

    func getSnapshot(in context: Context, completion: @escaping (NextPassEntry) -> Void) {
        completion(NextPassEntry(date: .now, pass: WatchStore.passes(from: .now).first))
    }

    func getTimeline(in context: Context, completion: @escaping (Timeline<NextPassEntry>) -> Void) {
        Task {
            await WatchStore.refreshOrbits()
            let now = Date()
            let passes = WatchStore.passes(from: now)
            // changes when a pass begins and when it ends; the countdowns run by themselves
            let times = ([now] + passes.flatMap { [$0.rise, $0.set].compactMap { $0 } }).filter { $0 >= now }.sorted()
            let entries = times.prefix(40).map { time in
                NextPassEntry(date: time, pass: passes.first { ($0.set ?? .distantFuture) > time })
            }
            completion(Timeline(entries: Array(entries), policy: .after(now + 6 * 3600)))
        }
    }
}

struct NextPassView: View {
    let entry: NextPassEntry
    @Environment(\.widgetFamily) private var family

    var body: some View {
        if let pass = entry.pass {
            let up = pass.isUp(entry.date)
            let name = pass.satellite.name
            let peak = "\(Int(pass.peakElevation.rounded()))°"
            switch family {
            case .accessoryInline:
                if let rise = pass.rise, !up {
                    Text("\(name) \(rise, style: .time) \(peak)")
                } else {
                    Text("\(name) is up, \(peak)")
                }
            case .accessoryCorner:
                Image(systemName: "dot.radiowaves.up.forward")
                    .widgetLabel { Text("\(name) ") + event(pass, up) }
            case .accessoryRectangular:
                VStack(alignment: .leading) {
                    Text(name).font(.headline).widgetAccentable()
                    HStack(spacing: 4) {
                        Text(up ? "Set" : "Rise")
                        event(pass, up)
                    }
                    Text("\(peak)  \(compass(pass.riseAzimuth))→\(compass(pass.setAzimuth))")
                }
                .frame(maxWidth: .infinity, alignment: .leading)
            default:
                VStack(spacing: 0) {
                    Text(name).font(.caption2.bold()).widgetAccentable()
                    event(pass, up).font(.caption)
                    Text(peak).font(.caption2)
                }
                .multilineTextAlignment(.center)
                .minimumScaleFactor(0.5)
            }
        } else if WatchStore.place == nil || WatchStore.orbitsDate == nil {
            Text("Open HamClock")
        } else {
            Text("No passes")
        }
    }

    /// counts down to the set if it is up, else to the rise
    private func event(_ pass: Pass, _ up: Bool) -> Text {
        guard let time = up ? pass.set : pass.rise else { return Text("Up") }
        return Text(timerInterval: entry.date...max(entry.date, time), countsDown: true)
    }
}
