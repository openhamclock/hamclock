//
//  ScopeView.swift
//  HamClockWatch
//
//  HamClock's sky dome (drawSatSkyDomeXY() in earthsat.cpp): north up, the horizon at the edge, straight
//  up in the middle.
//

import SwiftUI

struct ScopeView: View {
    @EnvironmentObject private var model: WatchModel

    var body: some View {
        if let satellite = model.onScope, let place = model.place {
            // slower by itself while the wrist is down
            TimelineView(.periodic(from: .now, by: 1)) { time in
                let pass = model.passes.first { $0.satellite == satellite }
                let look = satellite.look(from: place, at: time.date)
                VStack(spacing: 0) {
                    Canvas { context, size in
                        draw(&context, size, satellite, place, pass, look)
                    }
                    .overlay(alignment: .topLeading) { corner("Az", look.az) }
                    .overlay(alignment: .topTrailing) { corner("El", look.el) }
                    Text(status(pass, time.date)).font(.footnote.monospacedDigit().bold())
                        .foregroundStyle(pass?.isUp(time.date) == true ? .green : .orange)
                    if let old = satellite.oldOrbit(time.date) {
                        Text(old).font(.caption2).foregroundStyle(.red)
                    }
                }
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                .accessibilityElement(children: .combine)
            }
            .navigationTitle(satellite.name)
            .ignoresSafeArea(edges: .bottom)
            .contentShape(Rectangle())
            .onTapGesture(perform: model.showNextSatellite)
            .accessibilityAddTraits(.isButton)
            .accessibilityHint("Shows the next satellite")
        }
    }

    /// the dome leaves the corners free
    private func corner(_ label: String, _ degrees: Double) -> some View {
        Text("\(label)\n\(Int(degrees.rounded()))°").font(.footnote.monospacedDigit()).lineLimit(2)
    }

    private func status(_ pass: Pass?, _ now: Date) -> String {
        guard let pass = pass else { return "No pass within a day" }
        if !pass.isUp(now), let rise = pass.rise {
            return "Rise in \(countdown(rise.timeIntervalSince(now)))"
        }
        guard let set = pass.set else { return "Up all day" }
        return "Set in \(countdown(set.timeIntervalSince(now)))"
    }

    private func draw(_ context: inout GraphicsContext, _ size: CGSize, _ satellite: Satellite, _ place: Place,
                      _ pass: Pass?, _ look: HcLook) {
        let center = CGPoint(x: size.width / 2, y: size.height / 2)
        let radius = min(size.width, size.height) / 2 - 2
        let grid = GraphicsContext.Shading.color(Color(red: 0.2, green: 0.45, blue: 0.2))

        func point(_ el: Double, _ az: Double) -> CGPoint {
            let r = radius * (90 - max(0, el)) / 90
            return CGPoint(x: center.x + r * sin(az * .pi / 180), y: center.y - r * cos(az * .pi / 180))
        }
        func dot(_ p: CGPoint, _ r: CGFloat, _ color: Color) {
            context.fill(Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r)),
                         with: .color(color))
        }

        for az in stride(from: 0.0, to: 360, by: 30) {
            context.stroke(Path { $0.move(to: center); $0.addLine(to: point(0, az)) }, with: grid)
        }
        for el in [0.0, 30, 60] {
            let r = radius * (90 - el) / 90
            context.stroke(Path(ellipseIn: CGRect(x: center.x - r, y: center.y - r, width: 2 * r, height: 2 * r)),
                           with: el == 0 ? .color(.gray) : grid)
        }
        for (name, az) in [("N", 0.0), ("E", 90), ("S", 180), ("W", 270)] {
            context.draw(Text(name).font(.system(size: 10, weight: .bold)).foregroundStyle(.gray), at: point(9, az))
        }

        if let pass = pass, let rise = pass.rise, let set = pass.set {
            let step = set.timeIntervalSince(rise) / 60
            let track = (0...60).map { i -> CGPoint in
                let at = satellite.look(from: place, at: rise + Double(i) * step)
                return point(at.el, at.az)
            }
            context.stroke(Path { $0.addLines(track) }, with: .color(.white), lineWidth: 1.5)
            dot(track[0], 3, .green)            // rises here
            dot(track[60], 3, .red)             // sets here
        }
        if look.el >= 0 { dot(point(look.el, look.az), 5, .yellow) }
    }
}
