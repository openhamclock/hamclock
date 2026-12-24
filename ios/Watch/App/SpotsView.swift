//
//  SpotsView.swift
//  HamClockWatch
//
//  The On The Air and Live Spots screens.
//

import SwiftUI

struct OnTheAirView: View {
    var body: some View {
        SpotList(title: "On The Air", none: "Nobody is on the air.", every: 120, download: Activation.download) { a in
            VStack(alignment: .leading) {
                HStack {
                    Text(a.call).bold()
                    Spacer()
                    Text(String(format: "%.3f", a.megahertz)).monospacedDigit()
                }
                HStack {
                    Text("\(a.program) \(a.reference) \(a.mode)")
                    Spacer()
                    Text("\(max(0, Int(-a.time.timeIntervalSinceNow / 60))) min")
                }
                .font(.footnote)
                .foregroundStyle(.secondary)
            }
        }
    }
}

struct LiveSpotsView: View {
    let place: Place

    var body: some View {
        let grid = BandSpots.grid(place.latitude, place.longitude)
        SpotList(title: "Spots of \(grid)", none: "Nobody heard \(grid) in the last half hour.", every: 300) {
            try await BandSpots.download(latitude: place.latitude, longitude: place.longitude)
        } row: { band in
            HStack {
                Text("\(band.band)m").bold()
                Spacer()
                Text("\(band.count)")
                Spacer()
                Text(Measurement(value: band.farthest, unit: UnitLength.kilometers)
                    .formatted(.measurement(width: .abbreviated, usage: .road, numberFormatStyle: .number.precision(.fractionLength(0)))))
                    .foregroundStyle(.secondary)
            }
            .monospacedDigit()
            .accessibilityElement(children: .combine)
            .listRowInsets(EdgeInsets(top: 3, leading: 10, bottom: 3, trailing: 10))     // more bands at a glance
        }
    }
}

/// downloads when it appears, and again every so many seconds while it is on screen
private struct SpotList<Item: Identifiable, Row: View>: View {
    let title, none: String
    let every: TimeInterval
    let download: () async throws -> [Item]
    @ViewBuilder let row: (Item) -> Row

    @Environment(\.scenePhase) private var phase
    @State private var items: [Item]? = nil
    @State private var date = Date.distantPast
    @State private var failed = false

    var body: some View {
        List {
            if failed { Text("Could not get new spots. Check the connection.").font(.footnote).foregroundStyle(.red) }
            if let items = items {
                if items.isEmpty { Text(none) }
                ForEach(items) { item in row(item).lineLimit(1).minimumScaleFactor(0.7) }
            } else if !failed {
                Text("Getting spots…")
            }
        }
        .environment(\.defaultMinListRowHeight, 0)
        .navigationTitle(title)
        .task(id: phase) {
            while phase == .active, !Task.isCancelled {
                if abs(date.timeIntervalSinceNow) >= every {
                    do {
                        items = try await download()
                        (date, failed) = (Date(), false)
                    } catch {
                        failed = !Task.isCancelled
                    }
                }
                try? await Task.sleep(for: .seconds(30))
            }
        }
    }
}
