//
//  HamClockViewController.swift
//  HamClock
//
//  Main container view controller hosting WKWebView and native controls.
//

import Combine
import SwiftUI
import UIKit
import WebKit

class HamClockViewController: UIViewController, WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler,
                               UIGestureRecognizerDelegate {

    private var webView: WKWebView!
    private let activityIndicator = UIActivityIndicatorView(style: .large)
    private let statusLabel = UILabel()
    private let settingsButton = UIButton(type: .system)

    // Error recovery card components
    private let errorContainer = UIView()
    private let errorIcon = UIImageView()
    private let errorTitleLabel = UILabel()
    private let errorMessageLabel = UILabel()
    private let restartButton = UIButton(type: .system)
    private let errorSettingsButton = UIButton(type: .system)

    private let engine = EngineController.shared
    private var subscriptions: Set<AnyCancellable> = []
    private var slowStart: Timer?

    override var prefersStatusBarHidden: Bool {
        return true
    }

    override var prefersHomeIndicatorAutoHidden: Bool {
        return true
    }

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black

        setupWebView()
        setupOverlayUI()
        setupRecoveryUI()

        engine.page.sink { [weak self] url in self?.load(url) }.store(in: &subscriptions)
        engine.$status.sink { [weak self] status in self?.show(status) }.store(in: &subscriptions)

        // HamClock's first Setup shows the location, so find it (and ask, the first time) before starting
        LocationService.shared.locate { [weak self] place in
            guard let self = self else { return }
            self.engine.start(latitude: place?.latitude, longitude: place?.longitude)
            // "-open_settings YES" at launch: for the screenshots in .github/workflows/ios.yml
            // Not at once: with a known location this still runs in viewDidLoad, before there is a window
            if UserDefaults.standard.bool(forKey: "open_settings") { DispatchQueue.main.async { self.settingsTapped() } }
        }
    }

    private func setupWebView() {
        let config = WKWebViewConfiguration()
        config.allowsInlineMediaPlayback = true
        config.mediaTypesRequiringUserActionForPlayback = []
        config.preferences.javaScriptCanOpenWindowsAutomatically = true
        config.preferences.isTextInteractionEnabled = false     // no text here, only its magnifier taking touches

        // Page background and margin styling (viewport and pinch-pan live in liveweb-html.cpp)
        let source = """
        document.body.style.backgroundColor = '#000';
        document.body.style.margin = '0';
        document.body.style.padding = '0';
        """
        let script = WKUserScript(source: source, injectionTime: .atDocumentEnd, forMainFrameOnly: true)
        config.userContentController.addUserScript(script)

        // links that would open a new tab go to Safari
        let openSource = """
        window.open = function (u) {
            try { window.webkit.messageHandlers.hcOpen.postMessage(String(u)); } catch (e) {}
            return { close: function () {}, closed: false, focus: function () {} };
        };
        """
        config.userContentController.addUserScript(WKUserScript(source: openSource, injectionTime: .atDocumentStart,
                                                                forMainFrameOnly: true))
        config.userContentController.add(self, name: "hcOpen")

        // pages that live.html would embed (wind and ADS-B maps, call sign lookups) go to Safari too: some
        // show the station's location to their site, and ADS-B Exchange can't set its cookie in a frame (#670)
        config.userContentController.addUserScript(WKUserScript(source: "window.showEmbed = function (u) { window.open(u); };",
                                                                injectionTime: .atDocumentEnd, forMainFrameOnly: true))

        // on one tester's iPad the page never saw a tap end, yet our own buttons worked: find taps here (webTapped)
        config.userContentController.addUserScript(WKUserScript(source: "window.native_taps = true;",
                                                                injectionTime: .atDocumentStart, forMainFrameOnly: true))

        webView = WKWebView(frame: view.bounds, configuration: config)
        webView.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        webView.navigationDelegate = self
        webView.uiDelegate = self
        webView.isOpaque = false
        webView.backgroundColor = .black
        webView.scrollView.isScrollEnabled = true
        webView.scrollView.bounces = false
        webView.scrollView.minimumZoomScale = 1.0
        webView.scrollView.maximumZoomScale = 5.0
        webView.scrollView.contentInsetAdjustmentBehavior = .never
        webView.allowsLinkPreview = false
        #if DEBUG
        if #available(iOS 16.4, *) { webView.isInspectable = true }
        #endif
        let tap = UITapGestureRecognizer(target: self, action: #selector(webTapped(_:)))
        tap.allowedTouchTypes = [UITouch.TouchType.direct, .pencil].map { NSNumber(value: $0.rawValue) }
        tap.cancelsTouchesInView = false                    // the page still handles holds, drags and pinches
        tap.delegate = self
        webView.addGestureRecognizer(tap)
        view.addSubview(webView)
    }

    @objc private func webTapped(_ gesture: UITapGestureRecognizer) {
        let p = gesture.location(in: webView)
        webView.evaluateJavaScript("window.nativeTap && nativeTap(\(p.x), \(p.y))")
    }

    // alongside the web view's own recognizers, which would otherwise win
    func gestureRecognizer(_ gesture: UIGestureRecognizer,
                           shouldRecognizeSimultaneouslyWith other: UIGestureRecognizer) -> Bool {
        return true
    }

    private func setupOverlayUI() {
        activityIndicator.color = .systemCyan
        activityIndicator.translatesAutoresizingMaskIntoConstraints = false
        activityIndicator.startAnimating()
        view.addSubview(activityIndicator)

        statusLabel.text = "Starting HamClock engine..."
        statusLabel.textColor = .white
        statusLabel.font = .systemFont(ofSize: 16, weight: .medium)
        statusLabel.textAlignment = .center
        statusLabel.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(statusLabel)

        settingsButton.setImage(UIImage(systemName: "gearshape.fill"), for: .normal)
        settingsButton.tintColor = .white
        settingsButton.backgroundColor = UIColor(white: 0.0, alpha: 0.7)
        settingsButton.layer.cornerRadius = 20
        settingsButton.layer.borderWidth = 1.0
        settingsButton.layer.borderColor = UIColor(white: 1.0, alpha: 0.4).cgColor
        settingsButton.translatesAutoresizingMaskIntoConstraints = false
        settingsButton.accessibilityLabel = "HamClock Settings"
        settingsButton.addTarget(self, action: #selector(settingsTapped), for: .touchUpInside)

        let panGesture = UIPanGestureRecognizer(target: self, action: #selector(handleButtonPan(_:)))
        settingsButton.addGestureRecognizer(panGesture)
        view.addSubview(settingsButton)

        let twoFingerTap = UITapGestureRecognizer(target: self, action: #selector(settingsTapped))
        twoFingerTap.numberOfTouchesRequired = 2
        twoFingerTap.numberOfTapsRequired = 2
        view.addGestureRecognizer(twoFingerTap)

        NSLayoutConstraint.activate([
            activityIndicator.centerXAnchor.constraint(equalTo: view.centerXAnchor),
            activityIndicator.centerYAnchor.constraint(equalTo: view.centerYAnchor, constant: -20),

            statusLabel.topAnchor.constraint(equalTo: activityIndicator.bottomAnchor, constant: 16),
            statusLabel.centerXAnchor.constraint(equalTo: view.centerXAnchor),

            // the corner is the one place beside the clock's 5:3 picture on iPhone and iPad, upright or not.
            // an iPad on its side has only a low band there
            UIDevice.current.userInterfaceIdiom == .pad
                ? settingsButton.bottomAnchor.constraint(equalTo: view.bottomAnchor, constant: -7)
                : settingsButton.bottomAnchor.constraint(equalTo: view.safeAreaLayoutGuide.bottomAnchor, constant: -4),
            settingsButton.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -12),
            settingsButton.widthAnchor.constraint(equalToConstant: 40),
            settingsButton.heightAnchor.constraint(equalToConstant: 40)
        ])
    }

    private func setupRecoveryUI() {
        errorContainer.backgroundColor = UIColor(red: 0.12, green: 0.12, blue: 0.15, alpha: 0.96)
        errorContainer.layer.cornerRadius = 16
        errorContainer.layer.borderWidth = 1.0
        errorContainer.layer.borderColor = UIColor(white: 1.0, alpha: 0.2).cgColor
        errorContainer.layer.shadowColor = UIColor.black.cgColor
        errorContainer.layer.shadowOpacity = 0.5
        errorContainer.layer.shadowOffset = CGSize(width: 0, height: 4)
        errorContainer.layer.shadowRadius = 8
        errorContainer.translatesAutoresizingMaskIntoConstraints = false
        errorContainer.isHidden = true
        errorContainer.alpha = 0.0
        view.addSubview(errorContainer)

        let errorCardStack = UIStackView()
        errorCardStack.axis = .vertical
        errorCardStack.alignment = .center
        errorCardStack.spacing = 14
        errorCardStack.translatesAutoresizingMaskIntoConstraints = false
        errorContainer.addSubview(errorCardStack)

        errorIcon.image = UIImage(systemName: "exclamationmark.triangle.fill")
        errorIcon.tintColor = .systemOrange
        errorIcon.contentMode = .scaleAspectFit
        errorIcon.translatesAutoresizingMaskIntoConstraints = false
        errorIcon.heightAnchor.constraint(equalToConstant: 44).isActive = true
        errorIcon.widthAnchor.constraint(equalToConstant: 44).isActive = true
        errorCardStack.addArrangedSubview(errorIcon)

        errorTitleLabel.textColor = .white
        errorTitleLabel.font = .systemFont(ofSize: 18, weight: .bold)
        errorTitleLabel.textAlignment = .center
        errorCardStack.addArrangedSubview(errorTitleLabel)

        errorMessageLabel.textColor = UIColor(white: 0.8, alpha: 1.0)
        errorMessageLabel.font = .systemFont(ofSize: 14, weight: .regular)
        errorMessageLabel.textAlignment = .center
        errorMessageLabel.numberOfLines = 0
        errorCardStack.addArrangedSubview(errorMessageLabel)

        let buttonStack = UIStackView()
        buttonStack.axis = .horizontal
        buttonStack.spacing = 12
        buttonStack.distribution = .fillEqually
        buttonStack.translatesAutoresizingMaskIntoConstraints = false

        restartButton.setTitle("Start HamClock", for: .normal)
        restartButton.setTitleColor(.white, for: .normal)
        restartButton.backgroundColor = UIColor(red: 0.2, green: 0.45, blue: 0.8, alpha: 1.0)
        restartButton.titleLabel?.font = .systemFont(ofSize: 15, weight: .semibold)
        restartButton.layer.cornerRadius = 8
        restartButton.heightAnchor.constraint(equalToConstant: 42).isActive = true
        restartButton.addTarget(self, action: #selector(restartEngineTapped), for: .touchUpInside)

        errorSettingsButton.setTitle("HamClock Settings", for: .normal)
        errorSettingsButton.setTitleColor(.white, for: .normal)
        errorSettingsButton.backgroundColor = UIColor(white: 0.25, alpha: 1.0)
        errorSettingsButton.titleLabel?.font = .systemFont(ofSize: 15, weight: .semibold)
        errorSettingsButton.layer.cornerRadius = 8
        errorSettingsButton.heightAnchor.constraint(equalToConstant: 42).isActive = true
        errorSettingsButton.addTarget(self, action: #selector(settingsTapped), for: .touchUpInside)

        buttonStack.addArrangedSubview(restartButton)
        buttonStack.addArrangedSubview(errorSettingsButton)
        errorCardStack.addArrangedSubview(buttonStack)

        NSLayoutConstraint.activate([
            errorContainer.centerXAnchor.constraint(equalTo: view.centerXAnchor),
            errorContainer.centerYAnchor.constraint(equalTo: view.centerYAnchor),
            errorContainer.widthAnchor.constraint(lessThanOrEqualToConstant: 420),
            errorContainer.leadingAnchor.constraint(greaterThanOrEqualTo: view.leadingAnchor, constant: 24),
            errorContainer.trailingAnchor.constraint(lessThanOrEqualTo: view.trailingAnchor, constant: -24),

            errorCardStack.topAnchor.constraint(equalTo: errorContainer.topAnchor, constant: 20),
            errorCardStack.leadingAnchor.constraint(equalTo: errorContainer.leadingAnchor, constant: 20),
            errorCardStack.trailingAnchor.constraint(equalTo: errorContainer.trailingAnchor, constant: -20),
            errorCardStack.bottomAnchor.constraint(equalTo: errorContainer.bottomAnchor, constant: -20),

            buttonStack.widthAnchor.constraint(equalTo: errorCardStack.widthAnchor)
        ])
    }

    @objc private func handleButtonPan(_ gesture: UIPanGestureRecognizer) {
        let translation = gesture.translation(in: view)
        if let btn = gesture.view {
            btn.center = CGPoint(x: btn.center.x + translation.x, y: btn.center.y + translation.y)
        }
        gesture.setTranslation(.zero, in: view)
    }

    // MARK: - Engine

    private func show(_ status: EngineStatus) {
        slowStart?.invalidate()
        errorContainer.isHidden = true
        errorContainer.alpha = 0.0
        switch status {
        case .starting:
            activityIndicator.startAnimating()
            statusLabel.isHidden = false
            statusLabel.text = "Starting HamClock…"
            slowStart = Timer.scheduledTimer(withTimeInterval: 60, repeats: false) { [weak self] _ in
                // idle: still waiting for the user to answer the location question
                guard hc_engine_state() != HC_STATE_IDLE else { return }
                self?.showRecoveryUI(title: "HamClock is not responding",
                                     message: "It may be waiting for its data server. Check the internet connection "
                                        + "and the backend server in Settings, or start it again.")
            }
        case .running:
            break                                       // the page follows
        case .stopped:
            webView.load(URLRequest(url: URL(string: "about:blank")!))
            showRecoveryUI(title: "HamClock has stopped", message: "")
        }
    }

    private func load(_ url: URL) {
        webView.load(URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData))
    }

    private func showRecoveryUI(title: String, message: String) {
        activityIndicator.stopAnimating()
        statusLabel.isHidden = true
        errorTitleLabel.text = title
        errorMessageLabel.text = message
        errorMessageLabel.isHidden = message.isEmpty
        errorContainer.isHidden = false
        UIView.animate(withDuration: 0.25) {
            self.errorContainer.alpha = 1.0
        }
    }

    @objc private func restartEngineTapped() {
        engine.restart()
    }

    // MARK: - WKNavigationDelegate

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        guard engine.status == .running else { return }
        activityIndicator.stopAnimating()
        statusLabel.isHidden = true
    }

    /// HamClock's own page stays here; other pages go to Safari
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction,
                 decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        let url = action.request.url
        let embedded = action.targetFrame.map { !$0.isMainFrame } ?? false
        if embedded || url?.scheme == "about" || url?.host == "127.0.0.1" {
            decisionHandler(.allow)
        } else {
            openExternally(url)
            decisionHandler(.cancel)
        }
    }

    // the engine may need a moment to answer: try again
    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) {
        if (error as NSError).code == NSURLErrorCancelled { return }        // replaced by a newer load
        NSLog("[HamClockViewController] Connection failed: \(error.localizedDescription)")
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.0) { [weak self] in
            guard let self = self, self.engine.status == .running else { return }
            self.engine.showPage()
        }
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        NSLog("[HamClockViewController] WebContent process terminated")
        engine.showPage()
    }

    // MARK: - Links

    // window.open() from the page
    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        if let s = message.body as? String { openExternally(URL(string: s)) }
    }

    // target=_blank links
    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration,
                 for action: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
        openExternally(action.request.url)
        return nil
    }

    private func openExternally(_ url: URL?) {
        guard let url = url, ["http", "https"].contains(url.scheme?.lowercased()) else { return }
        UIApplication.shared.open(url)
    }

    // MARK: - Settings

    @objc private func settingsTapped() {
        guard presentedViewController == nil else { return }
        let panel = UIHostingController(rootView: SettingsPanel { [weak self] in self?.dismiss(animated: true) })
        panel.view.backgroundColor = .clear
        panel.modalPresentationStyle = .overFullScreen      // the clock stays visible around it
        panel.modalTransitionStyle = .crossDissolve
        panel.overrideUserInterfaceStyle = .dark
        present(panel, animated: true)
    }
}
