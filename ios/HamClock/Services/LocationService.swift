//
//  LocationService.swift
//  HamClock
//
//  Host location coordinator for seeding HamClock DE coordinates.
//

import CoreLocation
import Foundation

class LocationService: NSObject, ObservableObject, CLLocationManagerDelegate {
    static let shared = LocationService()

    @Published private(set) var authorized = false
    var refused: Bool { [.denied, .restricted].contains(locationManager.authorizationStatus) }

    private let locationManager = CLLocationManager()
    private var waiting: ((CLLocationCoordinate2D?) -> Void)?

    override private init() {
        super.init()
        locationManager.delegate = self
        locationManager.desiredAccuracy = kCLLocationAccuracyKilometer
    }

    /// Find this device, asking the user for permission the first time. done gets nil if that isn't
    /// allowed or fails. A recent position is used at once, unless fresh.
    func locate(fresh: Bool = false, _ done: @escaping (CLLocationCoordinate2D?) -> Void) {
        finish(nil)                                     // an earlier request, if any
        waiting = done
        switch locationManager.authorizationStatus {
        case .notDetermined:
            locationManager.requestWhenInUseAuthorization()
        case .authorizedWhenInUse, .authorizedAlways:
            if !fresh, let last = locationManager.location {
                finish(last.coordinate)
            } else {
                request()
            }
        default:
            finish(nil)
        }
    }

    private func request() {
        locationManager.requestLocation()
        // indoors it can take long: don't keep the clock waiting
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { [weak self] in
            self?.finish(self?.locationManager.location?.coordinate)
        }
    }

    private func finish(_ place: CLLocationCoordinate2D?) {
        let done = waiting
        waiting = nil
        done?(place)
    }

    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        let status = manager.authorizationStatus
        authorized = status == .authorizedWhenInUse || status == .authorizedAlways
        guard waiting != nil, status != .notDetermined else { return }
        if authorized {
            request()
        } else {
            finish(nil)
        }
    }

    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        finish(locations.last?.coordinate)
    }

    func locationManager(_ manager: CLLocationManager, didFailWithError error: Error) {
        NSLog("[LocationService] Location fetch failed: \(error.localizedDescription)")
        finish(manager.location?.coordinate)
    }
}
