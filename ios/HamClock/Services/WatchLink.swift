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
