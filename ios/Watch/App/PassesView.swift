//
//  PassesView.swift
//  HamClockWatch
//
//  The next day's passes of the chosen satellites. Tap one to see that satellite on the scope.
//

import SwiftUI

struct PassesView: View {
    let showScope: () -> Void
    @EnvironmentObject private var model: WatchModel

    var body: some View {
        List {
            if model.passes.isEmpty {
                Text("None of your satellites pass over you within a day.")
            }
            ForEach(model.passes) { pass in
                Button {
                    guard model.settings.screens.contains(.scope) else { return }
                    model.chosen = pass.satellite.name
                    showScope()
                } label: {
                    VStack(alignment: .leading) {
                        HStack {
                            Text(pass.satellite.name).bold()
                            Spacer()
                            if let rise = pass.rise {
                                Text(rise, style: .time)
                            } else {
                                Text("Up")
                            }
                        }
                        Text(details(pass)).font(.footnote).foregroundStyle(.secondary)
                        if let old = pass.satellite.oldOrbit(.now) {
                            Text(old).font(.caption2).foregroundStyle(.red)
                        }
                    }
                    .lineLimit(1)
                    .minimumScaleFactor(0.7)
                }
            }
        }
        .navigationTitle("Passes")
    }

    private func details(_ pass: Pass) -> String {
        let peak = "\(Int(pass.peakElevation.rounded()))°"
        guard let rise = pass.rise, let set = pass.set else { return peak }
        return "\(peak)  \(compass(pass.riseAzimuth))→\(compass(pass.setAzimuth))  "
            + countdown(set.timeIntervalSince(rise))
    }
}
