import SwiftUI

@main
struct HamClockApp: App {
    @StateObject private var engine = EngineController()

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environmentObject(engine)
                .onAppear { engine.start() }
        }
    }
}
