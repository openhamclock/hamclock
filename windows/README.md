# HamClock for Windows

An installer that puts HamClock on 64-bit Windows 10 and 11 as an ordinary program. It is a 64-bit
Intel program, which Windows 11 on ARM also runs, and a test on GitHub checks that. It needs no
administrator rights, and nothing else has to be installed first.

It holds the web version of HamClock (`../ESPHamClock`, its `hamclock-web-<size>` targets) at all
four sizes, and a small launcher, `HamClock.exe`, which starts it and shows it in its own window.
The [browser version](../wasm/README.md) and its Microsoft Store package run HamClock inside a web
browser. This one runs it as a program, so its RESTful API and Live Web work directly, as they do on
Linux.

## Files

- `build.sh`: builds everything and makes `dist/HamClock-Setup.exe`.
- `launcher.c`, `launcher.rc`, `launcher.manifest`, `resource.h`: `HamClock.exe`.
- `engine_unix.c`, `engine_windows.c`, `engine.rc`: linked with HamClock. They answer for the few Unix
  tools it runs to look things up (`netstat`, `ip`, `date` and so on), and give it an icon and version.
- `installer.nsi`, `installer.bmp`: the installer, for [NSIS](https://nsis.sourceforge.io).
- `test_setup.py`: installs it, runs HamClock at every size, checks its links to other programs, updates it and
  uninstalls it.
- `README.txt`, `licenses/`: installed with it.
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
- adds an icon in the notification area with Open, Settings and Quit
- stops HamClock when its window is closed, unless Settings says to keep it running
- makes sure HamClock is never left running on its own, even if `HamClock.exe` itself is stopped.

Settings, also in the Start menu as HamClock Settings, has the screen size, the backend, starting at sign-in, and the address other devices on the
network can use to show the same HamClock.

F11 shows it full screen.

HamClock can't update itself here (it is built with `NO_UPGRADE`). Running a newer installer updates
it and keeps the settings.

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
- **ADIF log**: an ordinary path works, such as `C:\Users\me\Documents\log.adi`.
- **Satellite alerts and Meshtastic** use `curl.exe`, which is part of Windows.

What HamClock does through a Raspberry Pi's pins isn't available: GPIO, KX3 control and I2C sensors.

## Build it on GitHub

[`.github/workflows/windows.yml`](../.github/workflows/windows.yml) builds and tests the installer for
every pull request and every change to `main` that touches `ESPHamClock/` or `windows/`. To run it by
hand, choose **Actions**, **Windows installer**, **Run workflow**. The result is the `HamClock-Setup`
artifact at the bottom of the run's page.

`release.yml` runs the same workflow and attaches `HamClock-Setup.exe` to the release.

## Build it on Windows

1. Install [MSYS2](https://www.msys2.org) and open **MSYS2 MSYS** from the Start menu.
2. Get the tools and the source. The `core.autocrlf` part keeps Unix line endings, which the build needs:

   ```sh
   pacman -S --needed git gcc make dash mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-nsis
   git clone -c core.autocrlf=input https://github.com/openhamclock/hamclock.git
   cd hamclock
   ```

3. Build:

   ```sh
   windows/build.sh               # everything: windows/dist/HamClock-Setup.exe
   windows/build.sh 1600x960      # one size, to try with windows/build/app/HamClock.exe
   ```

To test an installer, on a PC that doesn't have HamClock installed, run this in PowerShell or a
Command Prompt with Python 3:

```powershell
python windows\test_setup.py windows\dist\HamClock-Setup.exe
```

## Signing

The installer isn't signed, so Windows SmartScreen warns about a downloaded copy. Choosing
**More info**, then **Run anyway** installs it. Avoiding the warning takes a code signing certificate.
