# HamClock for Windows

An installer that puts HamClock on 64-bit Windows 10 and 11 as an ordinary program. It is a 64-bit
Intel program, which Windows 11 on ARM also runs, and a test on GitHub checks that. It needs no
administrator rights, and nothing else has to be installed first.

It holds the web version of HamClock (`../ESPHamClock`, its `hamclock-web-<size>` targets) at all
four sizes, and a small launcher, `HamClock.exe`, which starts it and shows it in its own window.
The [browser version](../wasm/README.md) runs HamClock inside a web browser. This one runs it as a
program, so its RESTful API and Live Web work directly, as they do on Linux. It is also on the
[Microsoft Store](https://apps.microsoft.com/detail/9MTSZ4H2XQWL) as "HamClock": see
[Microsoft Store package](#microsoft-store-package).

## Files

- `build.sh`: builds the programs, in `build/app/`.
- `launcher.c`, `launcher.rc`, `launcher.manifest`, `resource.h`: `HamClock.exe`.
- `engine_unix.c`, `engine_windows.c`, `engine.rc`: linked with HamClock. They answer for the few Unix
  tools it runs to look things up (`netstat`, `ip`, `date` and so on), and give it an icon and version.
- `build_msi.ps1`, `installer.wxs`, `msi_*`: the installer, `dist/HamClock-Setup.msi`, for
  [WiX Toolset 3.14](https://github.com/wixtoolset/wix3/releases).
- `test_setup.py`: installs it, runs HamClock at every size, checks its links to other programs, updates it and
  uninstalls it.
- `build_msix.ps1`, `AppxManifest.xml`, `install_msix_test.ps1`, `test_msix.py`: the same program as a Microsoft Store
  package.
- `README.txt`, `licenses/`: installed with it. `PRIVACY.txt` is shown by the installer.
- `build/`, `dist/`: build output, ignored by git.

## How it works

HamClock is a Unix program. MSYS2's gcc builds it into a real Windows program that calls
`msys-2.0.dll`, MSYS2's version of the Cygwin library, which does what Unix would do using Windows.
That file is installed along with HamClock.

`HamClock.exe`:

- runs the chosen size with no console window, on ports 8080, 8081 and 8082, or the next free ones
  counting up by 10
- opens `live.html` in Edge, or Chrome, as an app window with no tabs or address bar. If neither is
  there it uses the usual browser
- gives that window its own icon. Edge and Chrome only use the page's 16x16 one, which looks blurry on the taskbar
- adds an icon in the notification area with Open, Settings, the upload and antenna pages below, View Log, Open Log
  Folder and Quit. Closing Settings leaves HamClock running. Windows 11 hides a new icon behind ^, so the first time
  HamClock starts it shows a notification saying where the menu is
- stops HamClock when its window is closed, unless Settings says to keep it running
- makes sure HamClock is never left running on its own, even if `HamClock.exe` itself is stopped.

Settings, also in the Start menu as HamClock Settings, has the screen size, the backend, starting at sign-in, and the address other devices on the
network can use to show the same HamClock. It also shows HamClock's log as it grows, newest at the bottom; check
Stop scrolling log to read or copy from it while it stays put.

F11 shows it full screen. HamClock is scaled to fit its window; the best match for the screen in Settings looks sharpest.

HamClock can't update itself here (it is built with `NO_UPGRADE`). Running a newer installer updates
it and keeps the settings. So does uninstalling: delete `%LOCALAPPDATA%\HamClock` to remove them.

| What | Where |
|---|---|
| Program | `%LOCALAPPDATA%\Programs\HamClock` |
| Launcher settings | `%LOCALAPPDATA%\HamClock\HamClock.ini` |
| HamClock's settings and logs | `%LOCALAPPDATA%\HamClock\data` |
| Messages before HamClock's own log starts | `%LOCALAPPDATA%\HamClock\start-log.txt` |

## Radios, WSJT-X, GPS and logs

HamClock reaches other programs over the network, so they work as they do on Linux. Turn each one on in
HamClock's Setup.

- **rigctld and rotctld** come with [Hamlib](https://github.com/Hamlib/Hamlib/releases) for Windows. Start one
  in a Command Prompt, for example `rigctld -m 1035 -r COM3 -s 38400` with your radio's model number, port and
  speed, then give Setup the host `localhost` and port 4532 (rotctld: 4533).
- **flrig** needs only the host `localhost` and port 12345.
- **WSJT-X** and loggers that send UDP: choose Cluster and UDP, port 2237. To share WSJT-X with other programs
  such as GridTracker, give WSJT-X and Setup the same multicast address, for example `224.0.0.1`.
- **gpsd** runs on another computer: give its name or address.
- **A GPS on a COM port**: use NMEA with the port's name as the file, for example `COM3`. Device Manager lists it
  under Ports (COM & LPT).
- **ADIF log**: click the file in Setup to choose it. If its path is too long for HamClock, or has spaces, Setup shows
  `@PC:` and the file's name. From another computer or a phone, type a path such as `C:\Users\me\log.adi` instead.
- **Uploads and antennas in a browser**: while HamClock runs, right-click its icon next to the clock for these, or
  open them in your usual browser. The HamClock window has no address bar, and HamClock's screen doesn't link to
  them. Use 8090 in place of 8080 if HamClock had to move to the next ports.
  - [http://127.0.0.1:8080/adif.html](http://127.0.0.1:8080/adif.html) uploads your ADIF log
  - [http://127.0.0.1:8080/parks.html](http://127.0.0.1:8080/parks.html) uploads your POTA hunted parks CSV from
    pota.app
  - [http://127.0.0.1:8080/antennas.html](http://127.0.0.1:8080/antennas.html) sets up the antennas for the
    antenna widget
- **Satellite alerts and Meshtastic** use `curl.exe`, which is part of Windows.

What HamClock does through a Raspberry Pi's pins isn't available: GPIO, KX3 control and I2C sensors.

## Build it on GitHub

[`.github/workflows/windows.yml`](../.github/workflows/windows.yml) builds and tests the installer for
every pull request and every change to `main` that touches `ESPHamClock/` or `windows/`. To run it by
hand, choose **Actions**, **Windows installer**, **Run workflow**. The result is the `HamClock-Setup`
artifact at the bottom of the run's page.

`release.yml` runs the same workflow and attaches `HamClock-Setup.msi` to the release.

## Build it on Windows

1. Install [MSYS2](https://www.msys2.org) and open **MSYS2 MSYS** from the Start menu.
2. Get the tools and the source. The `core.autocrlf` part keeps Unix line endings, which the build needs:

   ```sh
   pacman -S --needed git gcc make dash mingw-w64-ucrt-x86_64-gcc
   git clone -c core.autocrlf=input https://github.com/openhamclock/hamclock.git
   cd hamclock
   ```

3. Build:

   ```sh
   windows/build.sh               # every size
   windows/build.sh 1600x960      # one size, to try with windows/build/app/HamClock.exe
   ```

4. For the installer, install [WiX Toolset 3.14](https://github.com/wixtoolset/wix3/releases), then in PowerShell:

   ```powershell
   windows\build_msi.ps1          # windows\dist\HamClock-Setup.msi
   ```

To test an installer, on a PC that doesn't have HamClock installed, run this in PowerShell or a
Command Prompt with Python 3:

```powershell
python windows\test_setup.py windows\dist\HamClock-Setup.msi
```

## Microsoft Store package

`build_msix.ps1` packs what `build.sh` built, `build/app/`, as `dist/HamClock-<version>.msix`, for the
Microsoft Store. Its version is HamClock's with the last part 0, as the Store wants: 4.35b07 is 4.35.7.0, and
4.35.0 is 4.35.100.0 so that it comes after its betas. The Windows workflow builds and tests it. With the
`MSIX_*` variables set as Partner Center shows under Product identity, it keeps it as the
`HamClock-Windows-msix` artifact, and the release attaches it as `HamClock-Windows-<tag>.msix`. The package
isn't signed: the Store signs it, and Windows installs it only from the Store.

To try a package on your own PC, turn on Developer Mode (Settings > System > For developers), then in PowerShell:

```powershell
windows\install_msix_test.ps1 -Msix HamClock-4.35.100.0.msix     # HamClock and HamClock Settings are in the Start menu
windows\install_msix_test.ps1 -Remove                             # remove it and its settings
```

`test_msix.py` installs it the same way.

In the package:

- Windows keeps HamClock's settings in a folder of the package's own, and removes them with it.
- Start at sign-in is turned on in Windows Settings > Apps > Startup. HamClock's Settings says so.
- The Start menu has HamClock and HamClock Settings. There is no desktop icon.
- HamClock.exe runs the chosen size as it is, `hamclock-web-<size>.exe`, as the package's folder is
  read-only. Windows Firewall asks about each size the first time it is used.

## Signing

The installer isn't signed, so Windows SmartScreen warns about a downloaded copy. Choosing
**More info**, then **Run anyway** installs it. Avoiding the warning takes a code signing certificate.

It is an MSI because Microsoft Defender's cloud check took the one made with NSIS, up to 4.35b03, for a virus, but not an
MSI of the same files.
