//
//  WatchPage.swift
//  HamClock
//
//  The settings panel's Apple Watch page: which screens and satellites the watch shows.
//

import SwiftUI

struct WatchPage: View {
    let back: () -> Void

    @ObservedObject private var link = WatchLink.shared
    @State private var settings = WatchSettings(.standard)
    @State private var names: [String] = []
    @State private var failed = false

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            VStack(alignment: .leading, spacing: 4) {
                Text("Apple Watch").font(.title2.bold())
                Text(status).font(.caption).foregroundColor(.hcMuted)
            }

            VStack(alignment: .leading, spacing: 6) {
                Text("Screens").font(.subheadline.bold())
                ForEach(settings.screens + WatchScreen.allCases.filter { !settings.screens.contains($0) }) { screen in
                    HStack(spacing: 8) {
                        choice(screen.title, on: settings.screens.contains(screen)) { toggle(screen, in: \.screens) }
                        Button { moveUp(screen) } label: { Image(systemName: "arrow.up") }
                            .buttonStyle(PanelButton(compact: true))
                            .frame(width: 52)
                            .disabled((settings.screens.firstIndex(of: screen) ?? 0) == 0)
                            .accessibilityLabel("Move \(screen.title) up")
                    }
                }
                Text("Turn the crown on the watch to change between them.").font(.caption).foregroundColor(.hcMuted)
            }

            VStack(alignment: .leading, spacing: 6) {
                Text("Satellites").font(.subheadline.bold())
                if names.isEmpty {
                    Text(failed ? "Could not get the satellite list. Check the connection." : "Getting the satellite list…")
                        .font(.caption)
                        .foregroundColor(failed ? .hcDanger : .hcMuted)
                    if failed {
                        Button("Try Again") { Task { await load() } }.buttonStyle(PanelButton(compact: true))
                    }
                } else {
                    LazyVGrid(columns: [GridItem(.adaptive(minimum: 92))], spacing: 6) {
                        ForEach(names, id: \.self) { name in
                            choice(name, on: settings.satellites.contains(name)) { toggle(name, in: \.satellites) }
                        }
                    }
                }
            }

            Button("‹ Back") {
                settings.save(to: .standard)
                link.send()
                back()
            }
            .buttonStyle(PanelButton())
        }
        .task { await load() }
    }

    private var status: String {
        if !link.paired { return "No Apple Watch is paired with this iPhone." }
        if !link.installed { return "To install HamClock on your watch, open the Watch app on this iPhone." }
        return "Sent to your watch when you tap Back."
    }

    private func choice(_ title: String, on: Bool, action: @escaping () -> Void) -> some View {
        Button(title, action: action)
            .buttonStyle(PanelButton(selected: on, compact: true))
            .accessibilityAddTraits(on ? .isSelected : [])
    }

    /// the last one stays on
    private func toggle<T: Equatable>(_ item: T, in list: WritableKeyPath<WatchSettings, [T]>) {
        if !settings[keyPath: list].contains(item) {
            settings[keyPath: list].append(item)
        } else if settings[keyPath: list].count > 1 {
            settings[keyPath: list].removeAll { $0 == item }
        }
    }

    private func moveUp(_ screen: WatchScreen) {
        guard let i = settings.screens.firstIndex(of: screen), i > 0 else { return }
        settings.screens.swapAt(i, i - 1)
    }

    private func load() async {
        failed = false
        guard let text = try? await Satellite.download() else {
            failed = true
            return
        }
        names = Satellite.parse(text).map(\.name)
        // forget those that are gone from the list, or they could never be turned off
        let known = settings.satellites.filter(names.contains)
        if !known.isEmpty { settings.satellites = known }
    }
}
