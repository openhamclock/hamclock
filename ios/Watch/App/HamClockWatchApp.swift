//
//  HamClockWatchApp.swift
//  HamClockWatch
//
//  Satellite passes, space weather and spots on the Apple Watch. It gets its own location and data, so it also
//  works away from the iPhone; the iPhone app only chooses what it shows (HamClock/UI/WatchPage.swift).
//

import CoreLocation
import SwiftUI
import WatchConnectivity
import WidgetKit

@main
struct HamClockWatchApp: App {
    @StateObject private var model = WatchModel()
    @Environment(\.scenePhase) private var phase

    var body: some Scene {
        WindowGroup {
            WatchScreens().environmentObject(model)
        }
        .onChange(of: phase) { _, phase in
            if phase == .active { model.refresh() }
        }
    }
}

private struct WatchScreens: View {
    @EnvironmentObject private var model: WatchModel
    @State private var screen: WatchScreen?
    private let tick = Timer.publish(every: 5, on: .main, in: .common).autoconnect()

    var body: some View {
        NavigationStack {                       // for the titles, beside the time
            TabView(selection: $screen) {
                ForEach(model.settings.screens) { s in
                    Group {
                        if s == .spaceWeather || s == .bands {
                            WeatherView(bands: s == .bands)
                        } else if s == .onTheAir {
                            OnTheAirView()
                        } else if s == .liveSpots, let place = model.place {
                            LiveSpotsView(place: place)
                        } else if let problem = model.problem {
                            VStack(spacing: 8) {
                                Text(problem).font(.footnote).multilineTextAlignment(.center)
                                Button("Try Again", action: model.refresh)
                            }
                        } else if s == .scope {
                            ScopeView()
                        } else {
                            PassesView { screen = .scope }
                        }
                    }
                    .tag(Optional(s))
                }
            }
            .tabViewStyle(.verticalPage)
        }
        .onReceive(tick) { _ in model.dropFinishedPasses() }
    }
}

/// Use from the main thread
final class WatchModel: NSObject, ObservableObject, CLLocationManagerDelegate, WCSessionDelegate {
    @Published private(set) var settings = WatchSettings(WatchStore.defaults)
    @Published private(set) var satellites: [Satellite] = []
    /// in the next day, soonest first
    @Published private(set) var passes: [Pass] = []
    @Published private(set) var weather = WatchStore.defaults.data(forKey: "weather")
        .flatMap { try? JSONDecoder().decode(SpaceWeather.self, from: $0) }
    /// why there are no satellites to show, or no Live Spots if the place is missing
    @Published private(set) var problem: String?
    /// the one on the scope; nil for the one with the next pass
    @Published var chosen: String?

    private let location = CLLocationManager()
    @Published private(set) var downloading = false

    var place: Place? { WatchStore.place }
    var onScope: Satellite? {
        satellites.first { $0.name == chosen } ?? passes.first?.satellite ?? satellites.first
    }

    override init() {
        super.init()
        location.delegate = self
        location.desiredAccuracy = kCLLocationAccuracyKilometer
        WCSession.default.delegate = self
        WCSession.default.activate()
        update()
    }

    /// each time the app opens
    func refresh() {
        switch location.authorizationStatus {
        case .notDetermined: location.requestWhenInUseAuthorization()
        case .authorizedWhenInUse, .authorizedAlways: location.requestLocation()
        default: break
        }
        downloading = true
        update()
        Task { @MainActor in
            async let orbits: Void = WatchStore.refreshOrbits()
            await refreshWeather()
            await orbits
            downloading = false
            update()
        }
    }

    /// if it is 10 minutes old, as often as HamClock gets the X-ray level
    @MainActor private func refreshWeather() async {
        if let weather = weather, abs(weather.date.timeIntervalSinceNow) < 600 { return }
        let new = await SpaceWeather.download()
        guard !new.isEmpty else { return }
        weather = new
        WatchStore.defaults.set(try? JSONEncoder().encode(new), forKey: "weather")
    }

    func showNextSatellite() {
        guard let now = satellites.firstIndex(where: { $0 == onScope }) else { return }
        chosen = satellites[(now + 1) % satellites.count].name
    }

    func dropFinishedPasses() {
        if passes.contains(where: { ($0.set ?? .distantFuture) < Date() }) { update() }
    }

    private func update() {
        settings = WatchSettings(WatchStore.defaults)
        satellites = WatchStore.satellites
        passes = WatchStore.passes(from: Date())
        if place == nil {
            problem = [.denied, .restricted].contains(location.authorizationStatus)
                ? "HamClock needs your location for satellite passes and Live Spots. Allow it in the watch’s Settings > Privacy & Security."
                : "Finding your location…"
        } else if WatchStore.orbitsDate == nil {
            problem = downloading ? "Getting satellite orbits…" : "Could not get the satellite orbits. Check the connection."
        } else if satellites.isEmpty {
            problem = "The satellites you chose are no longer in HamClock’s list. Choose others in HamClock on your iPhone."
        } else {
            problem = nil
        }
        WidgetCenter.shared.reloadAllTimelines()
    }

    // MARK: Location

    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        if [.authorizedWhenInUse, .authorizedAlways].contains(manager.authorizationStatus) {
            manager.requestLocation()
        }
        update()
    }

    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        guard let found = locations.last?.coordinate else { return }
        WatchStore.place = Place(latitude: found.latitude, longitude: found.longitude)
        update()
    }

    func locationManager(_ manager: CLLocationManager, didFailWithError error: Error) {
        NSLog("[HamClockWatch] location: \(error.localizedDescription)")    // the last one stays in use
    }

    // MARK: Settings from the iPhone

    func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
        if !session.receivedApplicationContext.isEmpty { take(session.receivedApplicationContext) }
    }

    func session(_ session: WCSession, didReceiveApplicationContext context: [String: Any]) {
        take(context)
    }

    private func take(_ context: [String: Any]) {
        let new = WatchSettings(context: context)
        DispatchQueue.main.async {
            guard new != self.settings else { return }
            new.save(to: WatchStore.defaults)
            self.chosen = nil
            self.update()
        }
    }
}
