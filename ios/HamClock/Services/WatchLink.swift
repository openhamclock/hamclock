//
//  WatchLink.swift
//  HamClock
//
//  Sends the watch what to show.
//

import WatchConnectivity

final class WatchLink: NSObject, ObservableObject, WCSessionDelegate {
    static let shared = WatchLink()

    @Published private(set) var paired = false
    @Published private(set) var installed = false

    /// false on an iPad
    var supported: Bool { WCSession.isSupported() }

    /// call once
    func start() {
        guard supported else { return }
        WCSession.default.delegate = self
        WCSession.default.activate()
    }

    /// Send the saved settings. The watch gets them when it can, also if HamClock isn't open there
    func send() {
        guard supported, WCSession.default.activationState == .activated,
              WCSession.default.isWatchAppInstalled else { return }
        do {
            try WCSession.default.updateApplicationContext(WatchSettings(.standard).context)
        } catch {
            NSLog("[WatchLink] \(error.localizedDescription)")
        }
    }

    /// Send HamClock's home location (DE) if it moved, for when the watch has no location of its own.
    /// Call from the main thread
    func sendHome() {
        let port = EngineController.shared.restPort
        guard supported, port > 0, let url = URL(string: "http://127.0.0.1:\(port)/get_de.txt") else { return }
        URLSession.shared.dataTask(with: URLRequest(url: url, timeoutInterval: 5)) { data, _, _ in
            guard let home = data.flatMap({ WatchSettings.home(fromDE: String(decoding: $0, as: UTF8.self)) })
            else { return }
            DispatchQueue.main.async {
                var settings = WatchSettings(.standard)
                guard settings.home != home else { return }
                settings.home = home
                settings.save(to: .standard)
                self.send()
            }
        }.resume()
    }

    private func refresh() {
        let (p, i) = (WCSession.default.isPaired, WCSession.default.isWatchAppInstalled)
        DispatchQueue.main.async { (self.paired, self.installed) = (p, i) }
        send()
    }

    func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
        if state == .activated { refresh() }
    }

    func sessionWatchStateDidChange(_ session: WCSession) { refresh() }
    func sessionDidBecomeInactive(_ session: WCSession) {}
    func sessionDidDeactivate(_ session: WCSession) { session.activate() }      // now another watch
}
