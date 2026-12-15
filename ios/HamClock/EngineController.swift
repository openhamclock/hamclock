import Foundation
import UIKit

enum EngineStatus {
    case starting, running, stopped
}

/// Owns the HamClock engine (C++ thread, see Engine/HamClockEngine.cpp) and tells the web view
/// which page to show. Use from the main thread.
final class EngineController: ObservableObject {
    @Published private(set) var url: URL?
    @Published private(set) var status: EngineStatus = .starting
    /// bumped to make the web view reload the page it already shows
    @Published private(set) var reloadToken = 0

    /// same default as the Android app; HamClock's built-in default server is gone
    private static let backend = "ohb.hamclock.app:80"

    private var started = false
    private var timer: Timer?
    private var shownGeneration: UInt32 = 0
    private var checking = false

    func start() {
        guard !started else { return }
        started = true

        // a clock on a shelf or a stand: never let the screen sleep
        UIApplication.shared.isIdleTimerDisabled = true

        hc_set_platform_handlers(hcOpenURL, hcClipboard, hcFetch)

        let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        let dir = support.appendingPathComponent("HamClock", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)

        if !hc_engine_start(dir.path, Self.backend) {
            status = .stopped
            return
        }

        timer = Timer.scheduledTimer(withTimeInterval: 0.4, repeats: true) { [weak self] _ in
            self?.poll()
        }
    }

    /// after HamClock's own Exit, or if the engine thread could not start
    func startAgain() {
        status = .starting
        hc_engine_restart(false, nil)
    }

    /// The app was in the background. iOS may have taken the engine's server sockets away, and
    /// the page's connection is gone either way: if the server doesn't answer, start HamClock on
    /// a new port, else just reload the page.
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
                    self.reloadToken += 1
                } else {
                    hc_engine_restart(false, nil)
                }
            }
        }
    }

    private func poll() {
        let state = hc_engine_state()

        if state == HC_STATE_STOPPED {
            if status != .stopped { status = .stopped }
            return
        }
        guard state == HC_STATE_RUNNING else {
            if status == .stopped { status = .starting }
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
                    self.url = URL(string: "http://127.0.0.1:\(port)/live.html")
                    self.status = .running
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
