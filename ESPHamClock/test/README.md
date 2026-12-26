# HamClock Test Suite

Quick reference for running the automated menu and UI test suite.

## Running Tests

Attach to an already running HamClock web instance:

```bash
python3 hctest.py run --url http://127.0.0.1:8080
```

> **Note:** If running the Playwright-based variant (`hctest_v1.py`):
> ```bash
> python3 hctest_v1.py run --url http://127.0.0.1:8080 --driver playwright
> ```

Or let the test harness launch and manage its own headless binary:

```bash
python3 hctest.py run --launch ./hamclock-web-800x480 --mock
```

## Help & Options

Detailed options and command help:

```bash
python3 hctest.py -h
python3 hctest.py run -h
```

### Common Commands

* **`run`** – Run menu and UI tests across chrome elements and pane choices:
  * `--suite {all,chrome,panes}` – Select test suite (default: `all`)
  * `--only <name>` – Filter to tests matching a string
  * `--panes <list>` – Test specific comma-separated pane choices
  * `--deep` – Tap each row inside menus
* **`discover`** – Scan the screen to discover tap spots and menu entry points.
* **`onta`** – Test On the Air scroll and refresh behaviors.
* **`mock`** – Run a standalone mock backend server.

## Serial GPS

`gps_serial_test.py` tests HamClock on Linux or Windows with a simulated GPS on a serial port: its time, its place,
following it when it moves, and each baud rate. It needs a `hamclock-web-800x480`, or on Windows an installed HamClock,
and leaves your own settings alone.

```bash
python3 gps_serial_test.py --install    # once: gets the simulator and a virtual null modem
python3 gps_serial_test.py              # about 6 minutes
```

* **Windows:** run `--install` from a terminal opened with "Run as administrator". It installs the
  [com0com](https://sourceforge.net/projects/com0com/) driver, with ports COM20 and COM21. To remove it, run
  `C:\Program Files\com0com\uninstall.exe`.
* **Linux:** `--install` builds and loads the [tty0tty](https://github.com/freemed/tty0tty) driver with `sudo`, until the
  next restart. If it can't, for example without the kernel's headers, the test uses a pseudo-terminal instead.

The simulator, [nmeasim](https://gitlab.com/nmeasim/nmeasim), goes in `~/.cache/hamclock-gps-test`, or
`%LOCALAPPDATA%\hamclock-gps-test` on Windows. Delete that folder to remove it.
