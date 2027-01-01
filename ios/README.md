# HamClock for iPhone and iPad

The same HamClock engine as every other version (`../ESPHamClock`, built as its web-only variant),
running on a thread inside the app, shown full screen in a `WKWebView`. It is the design of the
[Android app](../android/README.md). It runs on iPhone and iPad (iOS 15 or later), in every
orientation: when the screen turns, the view resizes and HamClock's page re-fits itself. Pinch to zoom.

The gear button (drag it out of the way), or a double tap with two fingers, opens the settings panel:
LAN access with QR codes, network name, backend server, display resolution, station location, and
HamClock's Setup.

```
ios/
  project.yml                 XcodeGen spec: builds the Xcode project (nothing generated is committed)
  HamClock/                   Swift app: engine controller and its settings, icon, privacy manifest
  HamClock/UI/                main screen (WKWebView) and the settings panel, after Android's and Vega's
  HamClock/Services/          location, Bonjour
  Watch/                      Apple Watch app and watch face widget: satellites, space weather, spots
  HamClock/Engine/            C++ host: runs hamclock_main() in-process, restarts, servers, HTTPS hand-off.
                              HamClock itself is built once per display size, into the frameworks
                              HCEngine1600, HCEngine2400 and HCEngine3200 (hc_ios_engine.h)
../vega/hcengine/kepler/engine  a few files shared with the Vega app, see project.yml
../.github/workflows/ios.yml  builds on a Mac in the cloud and uploads to TestFlight
```

What differs from the desktop build (`ESPHamClock/ArduinoLib.h`, `_IS_IOS`):

- iOS forbids `system()`, `popen()`, `fork()` and `exec*()`; they fail cleanly (`Engine/hc_ios_prefix.h`).
- HTTPS goes through `URLSession` instead of `curl` (`platform_connect_http`).
- Links open in Safari; paste reads the iOS clipboard.
- Pinched in, one finger moves the view instead of reaching HamClock (`ESPHamClock/liveweb-html.cpp`, `test/pinch_pan_test.py`).
- HamClock's servers (ports 8081, 8082 and 8080, or others if those are taken) can be reached from this
  device only, until you turn LAN access on; then from private addresses on your own network too
  (`Engine/hc_ios_sockets.cpp`). They stop while the app is in the background. When the app returns and
  the server is gone, it restarts HamClock.
- The device's location becomes HamClock's DE each time the app opens, if you allow it.
- No self-upgrade and no reboot or shutdown menu items (App Store rules). HamClock's
  Restart works; there is no Exit.
- "Big dialogs?" in Setup starts as Yes.
- For App Review: no holiday surprises (`santa.cpp`), no release notes behind the version number, no Setup
  fields for serial, I2C or upgrades, and no location lookup by IP address unless Setup's "IP Geolocate?" is on.
- Maps and call sign pages that other versions embed open in Safari.
- The settings panel links to the privacy policy and support, and shows the licenses in `HamClock/Licenses.txt`:
  add to it when HamClock includes new third-party code.
- No GPL code, whose terms the App Store's conflict with. `HamClock/Engine/hc_ios_ws.cpp` (WebSockets) and
  `hc_ios_line.cpp` (lines) replace `wsServer` and part of `Adafruit_RA8875.cpp`, which the other platforms use.
  For the same reason `hc_ios_color.cpp` replaces the CC BY-SA part of `color.cpp`,
  and `hc_ios_nearest.cpp` the GNU FDL part of `kd3tree.cpp`.
- The Moon picture is NASA's, in `hc_ios_moon.cpp`. The other platforms have a Lick Observatory photograph.
- The log and settings are never sent to the backend: no Post diagnostics (`NO_POST_DIAGS`).
- The screen stays on while the app is open. iOS pauses the app in the background.

## Apple Watch

A small app of its own (watchOS 10 or later), not HamClock's screen: a watch can't show that or run the
engine. It has a satellite scope, like HamClock's, a list of the next passes, space weather, HF band
conditions, On The Air, Live Spots (PSK Reporter, sent from your grid square in the last half hour), and
"Next Pass" and "Space Weather" complications. The iPhone app's settings panel > **Apple Watch** chooses its
satellites and screens.

The watch finds its own location and downloads the orbits from `ohb.hamclock.app` when they are half a
day old, so it works without the iPhone, and for days without a network. Without a location of its own, it
uses HamClock's home location (DE), which the iPhone app sends it (`get_de.txt`) when HamClock starts and
when the app goes to the background. The passes come from HamClock's
own orbit code, `../ESPHamClock/P13.cpp`; `test/passes_test.cpp` checks them.

The app and the complication share their data through the app group `group.<your bundle ID>`. The archive is
unsigned, so the `testflight` job signs the two watch parts locally with their entitlements before the export,
which keeps the app group (see set-up step 3 for what to register with Apple).

## Set up (no Mac needed, everything works from an iPhone)

You need three things: an Apple Developer account, an app record in App Store Connect, and a GitHub
account with a copy (fork) of this repository. About an hour, plus Apple's identity check.

### 1. Join the Apple Developer Program ($99 a year)

TestFlight needs it; the free account can't use it.

1. On the iPhone, install the **Apple Developer** app from the App Store and sign in with your Apple Account
   (two-factor authentication must be on).
2. Tap **Account**, then **Enroll Now**, choose **Individual**, and follow the steps: personal details,
   a photo of your driver's license or government ID, the agreement, and the payment. Use the same
   device for the whole enrollment.
3. Apple may take from a few minutes to a couple of days to approve. You get an email.
   (If the app doesn't offer enrollment in your region, use <https://developer.apple.com/programs/enroll/> in Safari.)

### 2. Find your Team ID

In Safari open <https://developer.apple.com/account>, tap **Membership details** and copy the
**Team ID** (10 letters and digits).

### 3. Choose a bundle ID and register the app

The OpenHamClock app is `org.openhamclock.hamclock`, the same ID as on Android. For your own build pick
another unique name in reverse-domain style, such as `com.yourcall.hamclock`: an ID belongs to one Apple account.

1. <https://developer.apple.com/account> > **Certificates, Identifiers & Profiles** > **Identifiers** > **+** >
   **App IDs** > **App** > Continue. Description `HamClock`, Bundle ID **Explicit** with your name. Register.
   For the Apple Watch app also register, in the same place: an **App Group** `group.<your bundle ID>`, and two
   App IDs, `<your bundle ID>.watchkitapp` and `<your bundle ID>.watchkitapp.widgets`, each with **App Groups**
   ticked and set to that group. They need no app record of their own: the watch app ships inside the iPhone app.
2. <https://appstoreconnect.apple.com> > **Apps** > **+** > **New App**. Platform **iOS**, name (must be
   unique on the App Store; the OpenHamClock app is `HamClock by OHB Team`, so use something like `HamClock by YourCall`; for
   TestFlight the name is only shown to your testers. Keep your copy on TestFlight: Apple rejects near-copies from the App Store), language, the bundle ID from step 1, and any SKU
   (e.g. `hamclock-ios`). Create.

### 4. Create an App Store Connect API key (lets GitHub sign and upload for you)

1. App Store Connect > **Users and Access** > **Integrations** > **App Store Connect API** > **Team Keys**.
   The first time, the Account Holder taps **Request Access**.
2. **+** > name it `GitHub`, access **Admin**. Apple's cloud signing of distribution certificates from
   `xcodebuild` needs an Admin key; an App Manager key often fails with "Cloud signing permission error".
3. Write down the **Issuer ID** (top of the page) and the key's **Key ID**, then **Download** the
   `AuthKey_XXXXXXXXXX.p8` file. Apple lets you download it **only once**; keep it private.
   On the iPhone, open it from the Files app with a text viewer and copy all of its text, including the
   `-----BEGIN PRIVATE KEY-----` lines.

### 5. Give GitHub the settings

Fork <https://github.com/openhamclock/hamclock> and put this branch in your fork. In your fork:
**Settings** > **Secrets and variables** > **Actions**.

| Kind | Name | Value |
|---|---|---|
| Variable | `IOS_BUNDLE_ID` | your bundle ID from step 3 |
| Variable | `APPLE_TEAM_ID` | your Team ID from step 2 |
| Secret | `ASC_KEY_ID` | the Key ID |
| Secret | `ASC_ISSUER_ID` | the Issuer ID |
| Secret | `ASC_KEY_P8` | the whole text of the `.p8` file |

(GitHub's mobile site works for this; if the settings look cramped, use "Request desktop website" in Safari.)

### 6. Build and send to TestFlight

1. Run the release workflow (`release.yml`), which calls `ios.yml` with the release tag and uploads to TestFlight
   when `IOS_BUNDLE_ID` is set. No separate `ios-v*` tag is used.
   A push to a branch whose name starts with `ios` only compiles and runs the app in a simulator (no
   secrets needed); its `compile-log` artifact has screenshots. You can also run **Actions** > **iOS** >
   **Run workflow** by hand, tick **Upload to TestFlight**, and optionally pass a release `tag`.
2. The `compile` job takes roughly 25 to 60 minutes (the engine is about 130 C++ files, built three times), then `testflight`
   archives, signs and uploads. If something fails, open the run and download the log artifact.
3. In App Store Connect > your app > **TestFlight**, the build shows "Processing" for a few minutes, then
   you may be asked the export-compliance question (the app declares that it uses no non-exempt
   encryption, so normally it isn't asked).

### 7. Install it on your iPhone and iPad

1. Install **TestFlight** from the App Store on each device, signed in with the same Apple Account.
2. In App Store Connect > TestFlight > **Internal Testing** > **+** create a group (e.g. `Me`), tick
   **Enable automatic distribution**, and add yourself (Account Holder and Admins can be internal testers).
3. Open TestFlight on the device, tap the app, **Install**. New builds appear there as you upload them,
   and each build is good for 90 days.

Internal testers (up to 100 people with App Store Connect accounts) need no Apple review. Giving the app
to other hams by link (external testing) needs a one-time beta review by Apple.

### First launch

The app asks for your location, then HamClock starts on its own Setup pages: enter your call sign and
options. After that it starts straight into the clock. Data comes from `ohb.hamclock.app`, as in the Android app.

## Building locally (if you have a Mac with Xcode 26+)

```sh
brew install xcodegen
cd ios
export HC_BUNDLE_ID=com.yourcall.hamclock HC_TEAM_ID=ABCDE12345
xcodegen generate && open HamClock.xcodeproj
```

## Not done yet

- Apple Watch: in TestFlight (4.35.4) but not yet tried on a real watch, including the complication and the
  iPhone sending its choices to the watch.
- Not yet run on a real device: expect a round or two of fixes after the first TestFlight build.
- Before an App Store release: App Privacy in App Store Connect must list the same data as
  `HamClock/PrivacyInfo.xcprivacy`.
