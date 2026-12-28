import Combine
import Foundation
import UIKit

enum EngineStatus {
    case starting, running, stopped
}

/// Owns the HamClock engine (C++ thread, see Engine/HamClockEngine.cpp) and the app's settings, and
/// tells the main screen which page to show. Use from the main thread.
final class EngineController: ObservableObject {
    static let shared = EngineController()

    @Published private(set) var status: EngineStatus = .starting
    /// port of the live page
    @Published private(set) var livePort = 0
    /// port of the antennas, ADIF and parks pages; -1 if none was free
    @Published private(set) var restPort = 0
    @Published private(set) var lanAccess = UserDefaults.standard.bool(forKey: "allow_external_access")
    /// the live page, each time it must be loaded (again)
    let page = PassthroughSubject<URL, Never>()

    var networkName: String { UserDefaults.standard.string(forKey: "mdns_name") ?? "hamclock" }
    var backend: String { UserDefaults.standard.string(forKey: "backend_host") ?? Self.defaultBackend }
    /// the width HamClock draws at: 1600 (x960), 2400 (x1440) or 3200 (x1920) pixels
    var displayWidth: Int {
        let saved = UserDefaults.standard.integer(forKey: "display_width")
        return saved > 0 ? saved : Self.defaultDisplayWidth
    }
    /// closest to the screens' own pixels
    static let defaultDisplayWidth = UIDevice.current.userInterfaceIdiom == .pad ? 2400 : 1600
    /// same default as the Android and Vega apps; HamClock's built-in default server is gone
    static let defaultBackend = "ohb.hamclock.app:80"

    var version: String {
        let v = String(cString: hc_engine_version())
        return v.hasPrefix("v") ? String(v.dropFirst()) : v
    }

    private var timer: Timer?
    private var shownGeneration: UInt32 = 0
    private var checking = false

    /// call once. location: the device's, if known
    func start(latitude: Double?, longitude: Double?) {
        hc_set_platform_handlers(hcOpenURL, hcClipboard, hcFetch)
        hc_engine_set_lan(lanAccess)
        hc_engine_set_size(Int32(displayWidth))
        if let latitude = latitude, let longitude = longitude {
            hc_engine_set_location(latitude, longitude)
        }

        let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dir = support.appendingPathComponent("HamClock", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)

        if !hc_engine_start(dir.path, backend) {
            status = .stopped
            return
        }

        timer = Timer.scheduledTimer(withTimeInterval: 0.4, repeats: true) { [weak self] _ in
            self?.poll()
        }
    }

    /// also starts HamClock again after its own Exit
    func restart(openSetup: Bool = false) {
        status = .starting
        hc_engine_restart(openSetup, backend)
    }

    // MARK: Settings

    func setLanAccess(_ on: Bool) {
        lanAccess = on
        UserDefaults.standard.set(on, forKey: "allow_external_access")
        hc_engine_set_lan(on)
        restart()
        announce()
    }

    /// nil if saved, else what is wrong with it
    func setNetworkName(_ typed: String) -> String? {
        let (ok, value) = Self.check(HC_SETTING_NAME, typed)
        guard ok else { return value }
        if value != networkName {
            UserDefaults.standard.set(value, forKey: "mdns_name")
            announce()
        }
        return nil
    }

    /// nil if saved, else what is wrong with it. HamClock restarts if it changed
    func setBackend(_ typed: String) -> String? {
        let (ok, value) = Self.check(HC_SETTING_BACKEND, typed)
        guard ok else { return value }
        if value != backend {
            UserDefaults.standard.set(value, forKey: "backend_host")
            restart()
        }
        return nil
    }

    /// HamClock restarts if it changed
    func setDisplayWidth(_ width: Int) {
        guard width != displayWidth else { return }
        UserDefaults.standard.set(width, forKey: "display_width")
        hc_engine_set_size(Int32(width))
        restart()
    }

    private static func check(_ which: Int32, _ typed: String) -> (Bool, String) {
        var out = [CChar](repeating: 0, count: 300)
        let ok = hc_check_setting(which, typed, &out, out.count)
        return (ok, String(cString: out))
    }

    /// Move HamClock's DE to this place while it runs. done(false) if HamClock didn't take it
    func setLocation(latitude: Double, longitude: Double, done: @escaping (Bool) -> Void) {
        guard restPort > 0, let url = URL(string: String(
            format: "http://127.0.0.1:%d/set_newde?lat=%.6f&lng=%.6f",
            locale: Locale(identifier: "en_US_POSIX"), restPort, latitude, longitude)) else {
            done(false)
            return
        }
        URLSession.shared.dataTask(with: URLRequest(url: url, timeoutInterval: 5)) { _, response, _ in
            let ok = (response as? HTTPURLResponse)?.statusCode == 200
            DispatchQueue.main.async { done(ok) }
        }.resume()
    }

    /// tell the local network where HamClock is, while LAN access is on
    private func announce() {
        if lanAccess, status == .running, let ip = Self.lanAddress() {
            BonjourService.shared.registerServices(name: networkName, ip: ip,
                                                   restPort: Int32(restPort), webPort: Int32(livePort))
        } else {
            BonjourService.shared.stopServices()
        }
    }

    /// This device's IPv4 address on Wi-Fi, a wired network or its own hotspot; not the mobile network's
    static func lanAddress() -> String? {
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0, let first = list else { return nil }
        defer { freeifaddrs(list) }
        for i in sequence(first: first, next: { $0.pointee.ifa_next }) {
            let name = String(cString: i.pointee.ifa_name)
            guard let addr = i.pointee.ifa_addr, addr.pointee.sa_family == UInt8(AF_INET),
                  Int32(i.pointee.ifa_flags) & IFF_UP != 0,
                  name.hasPrefix("en") || name.hasPrefix("bridge") else { continue }
            var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
            if getnameinfo(addr, socklen_t(MemoryLayout<sockaddr_in>.size), &host, socklen_t(host.count),
                           nil, 0, NI_NUMERICHOST) == 0 {
                return String(cString: host)
            }
        }
        return nil
    }

    // MARK: Engine state

    /// The app was in the background. iOS may have taken the engine's server sockets away, and
    /// the page's connection is gone either way: if the server doesn't answer, restart HamClock,
    /// else just reload the page.
    func didBecomeActive() {
        // at launch this fires before the server is up; only check a run whose page has been shown
        guard hc_engine_state() == HC_STATE_RUNNING,
              shownGeneration == hc_engine_generation() else { return }
        let port = hc_engine_live_port()
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let ok = hc_engine_port_ready(port, 500)
            DispatchQueue.main.async {
                guard let self = self else { return }
                if ok {
                    self.showPage()
                    self.announce()             // the network may have changed meanwhile
                } else {
                    self.restart()
                }
            }
        }
    }

    func showPage() {
        if livePort > 0, let url = URL(string: "http://127.0.0.1:\(livePort)/live.html") {
            page.send(url)
        }
    }

    private func poll() {
        let state = hc_engine_state()

        if state == HC_STATE_STOPPED {
            if status != .stopped { status = .stopped }
            return
        }
        guard state == HC_STATE_RUNNING else {
            if status != .starting { status = .starting }
            return
        }

        let generation = hc_engine_generation()
        let port = hc_engine_live_port()
        guard port > 0, generation != shownGeneration, !checking else { return }

        // show the page once the new run's server answers
        checking = true
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let ok = hc_engine_port_ready(port, 300)
            DispatchQueue.main.async {
                guard let self = self else { return }
                self.checking = false
                if ok && hc_engine_generation() == generation {
                    self.shownGeneration = generation
                    self.livePort = Int(port)
                    self.restPort = Int(hc_engine_rest_port())
                    self.status = .running
                    self.showPage()
                    self.announce()
                    WatchLink.shared.sendHome()
                }
            }
        }
    }
}

// MARK: - Calls from the engine (its own threads)

private func hcOpenURL(_ cURL: UnsafePointer<CChar>?) {
    guard let cURL = cURL, let url = URL(string: String(cString: cURL)),
          let scheme = url.scheme?.lowercased(), scheme == "http" || scheme == "https" else { return }
    DispatchQueue.main.async {
        UIApplication.shared.open(url)
    }
}

private func hcClipboard(_ buf: UnsafeMutablePointer<CChar>?, _ len: Int) -> Bool {
    guard let buf = buf, len > 1 else { return false }
    var text: String?
    let done = DispatchSemaphore(value: 0)
    DispatchQueue.main.async {
        text = UIPasteboard.general.string
        done.signal()
    }
    if done.wait(timeout: .now() + 1.0) == .timedOut { return false }
    guard let t = text, !t.isEmpty else { return false }
    let bytes = Array(t.utf8.prefix(len - 1))
    for (i, b) in bytes.enumerated() { buf[i] = CChar(bitPattern: b) }
    buf[bytes.count] = 0
    return true
}

private let fetchSession: URLSession = {
    let cfg = URLSessionConfiguration.ephemeral
    cfg.timeoutIntervalForRequest = 15
    cfg.timeoutIntervalForResource = 30
    cfg.urlCache = nil
    return URLSession(configuration: cfg)
}()

/// Stands in for HamClock's `curl` commands: fetch, write the body into the pipe, close it.
private func hcFetch(_ cURL: UnsafePointer<CChar>?, _ cAgent: UnsafePointer<CChar>?,
                     _ cHeader: UnsafePointer<CChar>?, _ fd: Int32) {
    guard let cURL = cURL, let url = URL(string: String(cString: cURL)) else {
        close(fd)
        return
    }
    var request = URLRequest(url: url)
    if let cAgent = cAgent {
        request.setValue(String(cString: cAgent), forHTTPHeaderField: "User-Agent")
    }
    if let cHeader = cHeader {
        let line = String(cString: cHeader)
        if let colon = line.firstIndex(of: ":") {
            let name = String(line[..<colon]).trimmingCharacters(in: .whitespaces)
            let value = String(line[line.index(after: colon)...]).trimmingCharacters(in: .whitespaces)
            if !name.isEmpty { request.setValue(value, forHTTPHeaderField: name) }
        }
    }

    fetchSession.dataTask(with: request) { data, _, error in
        // like curl --silent, hand over whatever body came, unless the transfer itself failed
        DispatchQueue.global(qos: .utility).async {
            if error == nil, let data = data {
                writeAll(fd, data)
            }
            close(fd)
        }
    }.resume()
}

private func writeAll(_ fd: Int32, _ data: Data) {
    data.withUnsafeBytes { (raw: UnsafeRawBufferPointer) in
        guard var p = raw.baseAddress else { return }
        var left = raw.count
        while left > 0 {
            let n = write(fd, p, left)
            if n < 0 {
                if errno == EINTR { continue }
                return                      // HamClock stopped reading
            }
            p += n
            left -= n
        }
    }
}
