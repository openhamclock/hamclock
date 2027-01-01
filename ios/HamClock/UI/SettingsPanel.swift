//
//  SettingsPanel.swift
//  HamClock
//
//  The settings overlay, after the Android and Vega apps' (android/.../SettingsPanelController.kt):
//  a main page with the everyday controls and the LAN access card, and a Settings page. Colors, sizes
//  and wording are Android's. Not here: Exit, start on boot and update checks, which iOS apps don't do.
//

import CoreImage.CIFilterBuiltins
import SwiftUI

extension Color {
    /// 0xRRGGBB, as in android/app/src/main/res/values/colors.xml
    init(hex: UInt32, alpha: Double = 1) {
        self.init(.sRGB, red: Double(hex >> 16 & 255) / 255, green: Double(hex >> 8 & 255) / 255,
                  blue: Double(hex & 255) / 255, opacity: alpha)
    }
    static let hcBackdrop = Color(hex: 0x020408, alpha: 0.60)
    static let hcPanel = Color(hex: 0x0E1420, alpha: 0.94)
    static let hcBorder = Color(hex: 0x78AAFF, alpha: 0.18)
    static let hcText = Color(hex: 0xE8EEFC)
    static let hcMuted = Color(hex: 0x8EA0C2)
    static let hcAccent = Color(hex: 0xFFB547)
    static let hcDanger = Color(hex: 0xFF5D6C)
}

struct PanelButton: ButtonStyle {
    var selected = false
    var compact = false

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(compact ? .footnote.bold() : .subheadline.bold())
            .multilineTextAlignment(.center)
            .foregroundColor(selected ? .hcAccent : .hcText)
            .padding(.horizontal, compact ? 12 : 16)
            .padding(.vertical, 8)
            .frame(maxWidth: .infinity, minHeight: 44)
            .background(RoundedRectangle(cornerRadius: 10)
                .fill(selected ? Color.hcAccent.opacity(0.15) : Color.white.opacity(0.06)))
            .overlay(RoundedRectangle(cornerRadius: 10)
                .stroke(selected ? Color.hcAccent.opacity(0.35) : Color.hcBorder))
            .opacity(configuration.isPressed ? 0.6 : 1)
    }
}

struct SettingsPanel: View {
    let close: () -> Void

    @ObservedObject private var engine = EngineController.shared
    @State private var onSettingsPage = false
    @State private var onLicensesPage = false
    // "-open_watch YES" at launch: for the screenshot in .github/workflows/ios.yml
    @State private var onWatchPage = UserDefaults.standard.bool(forKey: "open_watch")

    var body: some View {
        GeometryReader { space in
            let wide = space.size.width >= 640
            ZStack {
                Color.hcBackdrop.ignoresSafeArea()
                ScrollView {
                    Group {
                        if onSettingsPage {
                            SettingsPage { onSettingsPage = false }
                        } else if onLicensesPage {
                            LicensesPage { onLicensesPage = false }
                        } else if onWatchPage {
                            WatchPage { onWatchPage = false }
                        } else if wide {
                            HStack(alignment: .top, spacing: 24) {
                                controls.frame(maxWidth: .infinity)
                                LanCard().frame(maxWidth: .infinity)
                            }
                        } else {
                            VStack(spacing: 20) {
                                controls
                                LanCard()
                            }
                        }
                    }
                    .padding(24)
                    .background(RoundedRectangle(cornerRadius: 18).fill(Color.hcPanel))
                    .overlay(RoundedRectangle(cornerRadius: 18).stroke(Color.hcBorder))
                    .frame(maxWidth: wide ? 880 : 560)
                    .padding(12)
                    .frame(maxWidth: .infinity, minHeight: space.size.height)
                }
            }
        }
        .foregroundColor(.hcText)
    }

    private var controls: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("HamClock").font(.title2.bold())
            VStack(alignment: .leading, spacing: 3) {
                Text("Engine \(statusText)  ·  v\(engine.version)")
                if engine.status == .running {
                    Text("Live :\(String(engine.livePort))  ·  REST \(restText)  ·  "
                        + (engine.lanAccess ? "LAN on" : "this device only"))
                    if engine.livePort != 8081 {
                        Text("Port 8081 was in use by another app. The live clock uses port \(String(engine.livePort)).")
                            .foregroundColor(.hcAccent)
                    }
                    if engine.restPort != 8080 {
                        Text("Port 8080 was in use by another app. " + (engine.restPort > 0
                            ? "Using port \(String(engine.restPort))." : "The REST API is off."))
                            .foregroundColor(.hcAccent)
                    }
                }
            }
            .font(.caption)
            .foregroundColor(.hcMuted)
            .padding(.bottom, 8)

            Button("Resume HamClock", action: close).buttonStyle(PanelButton())
            Button(engine.lanAccess ? "LAN Access: On" : "LAN Access: Off") {
                engine.setLanAccess(!engine.lanAccess)
            }
            .buttonStyle(PanelButton(selected: engine.lanAccess))
            .disabled(engine.status == .starting)
            Button("Settings…") { onSettingsPage = true }.buttonStyle(PanelButton())
            if WatchLink.shared.supported {
                Button("Apple Watch…") { onWatchPage = true }.buttonStyle(PanelButton())
            }
            Button("Setup HamClock") {
                engine.restart(openSetup: true)
                close()
            }
            .buttonStyle(PanelButton())
            HStack(spacing: 8) {
                Link("Privacy Policy", destination: URL(string:
                    "https://github.com/openhamclock/hamclock/blob/main/privacy-policy.md#iphone-and-ipad-app")!)
                Link("Support", destination: URL(string: "https://github.com/openhamclock/hamclock/issues")!)
                Button("Licenses") { onLicensesPage = true }
            }
            .buttonStyle(PanelButton(compact: true))
        }
    }

    private var statusText: String {
        switch engine.status {
        case .starting: return "starting"
        case .running: return "running"
        case .stopped: return "stopped"
        }
    }

    private var restText: String { engine.restPort > 0 ? ":\(engine.restPort)" : "off" }
}

// MARK: - LAN access card

private enum Endpoint: String, CaseIterable {
    case live, antennas, adif, parks

    var title: String {
        switch self {
        case .live: return "Live Clock"
        case .antennas: return "Antennas"
        case .adif: return "ADIF Log"
        case .parks: return "POTA Parks"
        }
    }

    var guidance: String {
        switch self {
        case .live: return "Scan, or open on a phone or computer:"
        case .antennas: return "Antenna configuration page:"
        case .adif: return "ADIF log upload page:"
        case .parks: return "POTA hunted parks upload page:"
        }
    }
}

private struct LanCard: View {
    @ObservedObject private var engine = EngineController.shared
    @State private var endpoint = Endpoint.live
    @State private var ip: String?
    @State private var host = ""
    @State private var restUp = false
    @State private var copied = false
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        VStack(spacing: 10) {
            if engine.lanAccess {
                on
            } else {
                Text("LAN access is off").font(.headline).frame(maxWidth: .infinity, alignment: .leading)
                Text("Turn it on to open HamClock from a phone, tablet or computer on your home network, "
                    + "for example to change HamClock’s settings with a keyboard.")
                    .font(.footnote)
                    .foregroundColor(.hcMuted)
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
        }
        .padding(18)
        .background(RoundedRectangle(cornerRadius: 14)
            .fill(engine.lanAccess ? Color.hcAccent.opacity(0.08) : Color.white.opacity(0.04)))
        .overlay(RoundedRectangle(cornerRadius: 14)
            .stroke(engine.lanAccess ? Color.hcAccent.opacity(0.35) : Color.hcBorder))
        .onAppear(perform: refresh)
        .onReceive(tick) { _ in refresh() }
    }

    @ViewBuilder private var on: some View {
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 6) {
            ForEach(Endpoint.allCases, id: \.self) { e in
                Button(e.title) { endpoint = e }
                    .buttonStyle(PanelButton(selected: e == endpoint, compact: true))
                    .accessibilityAddTraits(e == endpoint ? .isSelected : [])
            }
        }
        if engine.status != .running {
            Text("Restarting HamClock…").font(.caption).foregroundColor(.hcMuted)
        } else if port <= 0 {
            Text("This page is off: its ports are in use by other apps.").font(.caption).foregroundColor(.hcDanger)
        } else if endpoint != .live && !restUp {
            Text("This page opens once HamClock’s Setup is done.").font(.caption).foregroundColor(.hcMuted)
        } else if let ip = ip {
            let url = "http://\(ip):\(port)/\(endpoint.rawValue).html"
            Text(endpoint.guidance).font(.caption).foregroundColor(.hcMuted)
            if let image = qrCode(url) {
                Image(uiImage: image)
                    .interpolation(.none)
                    .resizable()
                    .frame(width: 138, height: 138)
                    .padding(6)
                    .background(Color.white)
                    .cornerRadius(8)
                    .accessibilityLabel("QR code for \(url)")
            }
            if !host.isEmpty {
                Text(verbatim: "http://\(host):\(port)/\(endpoint.rawValue).html").font(.footnote.bold())
                    .foregroundColor(.hcAccent)
                Text(verbatim: "or \(url)").font(.caption)
            } else {
                Text(url).font(.footnote.bold()).foregroundColor(.hcAccent)
            }
            Button(copied ? "Copied" : "Copy URL") {
                UIPasteboard.general.string = url
                copied = true
                DispatchQueue.main.asyncAfter(deadline: .now() + 2) { copied = false }
            }
            .buttonStyle(PanelButton(compact: true))
            .frame(width: 140)
            Text("Other devices can connect while HamClock is on this screen.").font(.caption).foregroundColor(.hcMuted)
        } else {
            Text("No network address found. Check the Wi-Fi connection.").font(.caption).foregroundColor(.hcDanger)
        }
    }

    private var port: Int { endpoint == .live ? engine.livePort : engine.restPort }

    private func refresh() {
        guard engine.lanAccess else { return }
        ip = EngineController.lanAddress()
        host = BonjourService.shared.host
        let rest = Int32(engine.restPort)
        DispatchQueue.global(qos: .utility).async {
            let up = hc_engine_port_ready(rest, 300)
            DispatchQueue.main.async { restUp = up }
        }
    }

    private func qrCode(_ text: String) -> UIImage? {
        let filter = CIFilter.qrCodeGenerator()
        filter.message = Data(text.utf8)
        filter.correctionLevel = "M"
        guard let image = filter.outputImage,
              let cg = CIContext().createCGImage(image, from: image.extent) else { return nil }
        return UIImage(cgImage: cg)
    }
}

// MARK: - Settings page

private struct SettingsPage: View {
    let back: () -> Void

    @ObservedObject private var engine = EngineController.shared
    @ObservedObject private var location = LocationService.shared
    @State private var name = EngineController.shared.networkName
    @State private var backend = EngineController.shared.backend
    @State private var width = EngineController.shared.displayWidth
    @State private var nameError: String?
    @State private var backendError: String?
    @State private var locationNote = ""
    @State private var host = ""
    private let tick = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            VStack(alignment: .leading, spacing: 4) {
                Text("HamClock Settings").font(.title2.bold())
                Text("Saved on this device when you tap Back.").font(.caption).foregroundColor(.hcMuted)
            }

            section("Network Name", help: nameError ?? nameHelp, isError: nameError != nil) {
                HStack(spacing: 8) {
                    field("hamclock", $name, label: "Network Name")
                    Text(".local").font(.footnote).foregroundColor(.hcMuted)
                }
            }

            section("Backend Server (host:port)",
                    help: backendError ?? "Where HamClock gets its data. Leave empty for default. "
                        + "HamClock restarts if you change it.",
                    isError: backendError != nil) {
                field(EngineController.defaultBackend, $backend, label: "Backend Server")
                    .keyboardType(.URL)
            }

            section("Display Resolution",
                    help: "Higher resolutions are sharper but use more battery and memory. "
                        + "HamClock restarts if you change it.",
                    isError: false) {
                HStack(spacing: 8) {
                    ForEach([1600, 2400, 3200], id: \.self) { w in
                        Button("\(String(w))x\(String(w * 3 / 5))") { width = w }
                            .buttonStyle(PanelButton(selected: w == width, compact: true))
                            .accessibilityAddTraits(w == width ? .isSelected : [])
                    }
                }
            }

            section("Station Location", help: locationHelp, isError: false) {
                HStack(spacing: 12) {
                    Text(locationNote.isEmpty ? (location.authorized ? "Allowed" : "Not allowed (set it in HamClock’s Setup)")
                                              : locationNote)
                        .font(.footnote)
                        .foregroundColor(location.authorized ? .hcText : .hcMuted)
                        .frame(maxWidth: .infinity, alignment: .leading)
                    Button(location.authorized ? "Update Location" : "Use Device Location", action: updateLocation)
                        .buttonStyle(PanelButton(compact: true))
                        .frame(maxWidth: 180)
                }
            }

            Button("‹ Back", action: save).buttonStyle(PanelButton())
        }
        .onReceive(tick) { _ in host = BonjourService.shared.host }
    }

    private func section<Content: View>(_ title: String, help: String, isError: Bool,
                                        @ViewBuilder content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.subheadline.bold())
            content()
            Text(help).font(.caption).foregroundColor(isError ? .hcDanger : .hcMuted)
        }
    }

    private func field(_ hint: String, _ value: Binding<String>, label: String) -> some View {
        TextField(hint, text: value)
            .font(.subheadline)
            .textInputAutocapitalization(.never)
            .disableAutocorrection(true)
            .submitLabel(.done)
            .padding(12)
            .background(RoundedRectangle(cornerRadius: 10).fill(Color.white.opacity(0.06)))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(Color.hcBorder))
            .accessibilityLabel(label)
    }

    private var nameHelp: String {
        if !engine.lanAccess { return "Used while LAN access is on." }
        if BonjourService.shared.denied {
            return "iOS blocks this. Allow HamClock in the Settings app > Privacy & Security > Local Network."
        }
        if host.isEmpty { return "Checking that \(engine.networkName).local is free…" }
        if host != "\(engine.networkName).local" {
            return "That name is taken on your network, so this device uses \(host)."
        }
        return "Other devices can open http://\(host):\(engine.livePort)/live.html"
    }

    private var locationHelp: String {
        "Sets your grid square, local times and satellite passes each time HamClock opens. "
            + "HamClock sends the location to its backend server to get your weather."
    }

    private func updateLocation() {
        if location.refused {
            // iOS asks only once; after that only its Settings app can allow it
            if let url = URL(string: UIApplication.openSettingsURLString) { UIApplication.shared.open(url) }
            return
        }
        locationNote = "Finding location…"
        location.locate(fresh: true) { place in
            guard let place = place else {
                locationNote = "Location unavailable"
                return
            }
            engine.setLocation(latitude: place.latitude, longitude: place.longitude) { ok in
                locationNote = ok ? "Station location updated" : "Could not update: finish HamClock’s Setup first"
            }
        }
    }

    private func save() {
        nameError = engine.setNetworkName(name)
        guard nameError == nil else { return }
        backendError = engine.setBackend(backend)
        guard backendError == nil else { return }
        engine.setDisplayWidth(width)
        back()
    }
}
