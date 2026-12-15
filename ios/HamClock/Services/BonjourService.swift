//
//  BonjourService.swift
//  HamClock
//
//  Bonjour / mDNS service advertiser for local network discovery, and the <name>.local host name.
//

import Foundation

class BonjourService: NSObject, NetServiceDelegate {
    static let shared = BonjourService()

    private var services: [NetService] = []

    /// the host name in use, e.g. "hamclock.local"; "" until the network has confirmed it
    var host: String { String(cString: hc_mdns_host()) }
    /// the user has refused the app access to the local network
    var denied: Bool { hc_mdns_denied() }

    func registerServices(name: String, ip: String, restPort: Int32, webPort: Int32) {
        stopServices()
        hc_mdns_start(name, ip)

        if restPort > 0 {
            publish(type: "_hamclock._tcp.", name: name, port: restPort, txt: ["web_port": "\(webPort)"])
        }
        publish(type: "_http._tcp.", name: "\(name)-Web", port: webPort, txt: ["path": "/live.html"])
    }

    func stopServices() {
        hc_mdns_stop()
        services.forEach { $0.stop() }
        services = []
    }

    private func publish(type: String, name: String, port: Int32, txt: [String: String]) {
        let service = NetService(domain: "local.", type: type, name: name, port: port)
        service.delegate = self
        service.setTXTRecord(NetService.data(fromTXTRecord: txt.mapValues { Data($0.utf8) }))
        service.publish()
        services.append(service)
    }

    func netService(_ sender: NetService, didNotPublish errorDict: [String: NSNumber]) {
        NSLog("[BonjourService] Failed to publish \(sender.name): \(errorDict)")
    }
}
