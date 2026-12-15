import SwiftUI

struct ContentView: View {
    @EnvironmentObject var engine: EngineController
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()

            HamClockWebView(url: engine.url, reloadToken: engine.reloadToken)

            if engine.status == .stopped {
                VStack(spacing: 16) {
                    Text("HamClock has stopped")
                        .font(.title2)
                        .foregroundColor(.white)
                    Button("Start HamClock") { engine.startAgain() }
                        .buttonStyle(.borderedProminent)
                        .tint(.orange)
                }
            } else if engine.url == nil {
                VStack(spacing: 12) {
                    ProgressView().tint(.orange)
                    Text("Starting HamClock…")
                        .foregroundColor(.orange)
                }
            }
        }
        // the HamClock picture fills the screen; no status bar or home indicator on top of it
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
        .preferredColorScheme(.dark)
        .onChange(of: scenePhase) { phase in
            if phase == .active { engine.didBecomeActive() }
        }
    }
}
