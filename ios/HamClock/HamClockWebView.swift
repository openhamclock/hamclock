import SwiftUI
import WebKit

/// Shows HamClock's Live Web page. The page fits itself to the view, so turning the iPhone or
/// iPad (or resizing a Split View window) just resizes this view and the page redraws.
struct HamClockWebView: UIViewRepresentable {
    let url: URL?
    let reloadToken: Int

    // Before the page loads: links that would open a new tab go to Safari instead.
    private static let openScript = """
    window.open = function (u) {
        try { window.webkit.messageHandlers.hcOpen.postMessage(String(u)); } catch (e) {}
        return { close: function () {}, closed: false, focus: function () {} };
    };
    """

    // The page has no viewport tag, so iOS would lay it out 980 points wide. Make it the real
    // width of the view (before the page's own onload sizes its canvas).
    private static let viewportScript = """
    (function () {
        var m = document.createElement('meta');
        m.name = 'viewport';
        m.content = 'width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover';
        document.head.appendChild(m);
    })();
    """

    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeUIView(context: Context) -> WKWebView {
        let content = WKUserContentController()
        content.addUserScript(WKUserScript(source: Self.openScript,
                                           injectionTime: .atDocumentStart, forMainFrameOnly: true))
        content.addUserScript(WKUserScript(source: Self.viewportScript,
                                           injectionTime: .atDocumentEnd, forMainFrameOnly: true))
        content.add(context.coordinator, name: "hcOpen")

        let config = WKWebViewConfiguration()
        config.userContentController = content
        config.allowsInlineMediaPlayback = true

        let web = WKWebView(frame: .zero, configuration: config)
        web.navigationDelegate = context.coordinator
        web.uiDelegate = context.coordinator
        web.isOpaque = false
        web.backgroundColor = .black
        web.scrollView.backgroundColor = .black
        web.scrollView.contentInsetAdjustmentBehavior = .never
        web.scrollView.isScrollEnabled = false
        web.scrollView.bounces = false
        web.scrollView.minimumZoomScale = 1
        web.scrollView.maximumZoomScale = 1
        web.scrollView.pinchGestureRecognizer?.isEnabled = false
        web.allowsLinkPreview = false
        #if DEBUG
        if #available(iOS 16.4, *) { web.isInspectable = true }
        #endif
        context.coordinator.web = web
        return web
    }

    func updateUIView(_ web: WKWebView, context: Context) {
        let c = context.coordinator
        if c.currentURL != url {
            c.currentURL = url
            c.lastReloadToken = reloadToken
            if let url = url {
                web.load(URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData))
            } else {
                web.load(URLRequest(url: URL(string: "about:blank")!))
            }
        } else if c.lastReloadToken != reloadToken {
            c.lastReloadToken = reloadToken
            if url != nil { web.reloadFromOrigin() }
        }
    }

    final class Coordinator: NSObject, WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler {
        weak var web: WKWebView?
        var currentURL: URL?
        var lastReloadToken = 0

        private func openExternally(_ url: URL) {
            guard let scheme = url.scheme?.lowercased(), scheme == "http" || scheme == "https" else { return }
            UIApplication.shared.open(url)
        }

        private func isOurs(_ url: URL?) -> Bool {
            guard let url = url else { return false }
            return url.scheme == "about" || url.host == "127.0.0.1"
        }

        // window.open() from the page
        func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
            if message.name == "hcOpen", let s = message.body as? String, let url = URL(string: s) {
                openExternally(url)
            }
        }

        // target=_blank links
        func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration,
                     for navigationAction: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
            if let url = navigationAction.request.url { openExternally(url) }
            return nil
        }

        func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction,
                     decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
            if isOurs(navigationAction.request.url) {
                decisionHandler(.allow)
            } else {
                if let url = navigationAction.request.url { openExternally(url) }
                decisionHandler(.cancel)
            }
        }

        // the engine may need a moment to answer: try again
        func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!,
                     withError error: Error) {
            let wanted = currentURL
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.0) { [weak self] in
                guard let self = self, let wanted = wanted, self.currentURL == wanted else { return }
                webView.load(URLRequest(url: wanted, cachePolicy: .reloadIgnoringLocalCacheData))
            }
        }

        func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
            if currentURL != nil { webView.reload() }
        }
    }
}
