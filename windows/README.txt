HamClock for Windows
====================

This is HamClock @VERSION@. It is not digitally signed, so Windows may warn
you about it when you install it.

Start it from the desktop or the Start menu. The first time, enter your call
sign and location, then click Done.

Press F11 to fill the whole screen with HamClock, and F11 again to go back.
HamClock keeps its shape, so a wide screen has black bars at the sides.

To change the screen size, choose HamClock Settings in the Start menu.

Closing the window stops HamClock. While it runs there is also a HamClock
icon in the notification area, next to the clock. Right-click it for
Settings, the same as in the Start menu, the ADIF, POTA and antenna pages
below, View Log, Open Log Folder, or Quit.
Closing Settings leaves HamClock running. Windows 11 may hide the icon:
click ^ next to the clock to see it, or drag it out to keep it in view.
HamClock says so once, the first time it starts.

Settings also shows HamClock's log as it grows, newest at the bottom. Check
Stop scrolling log to read or copy from it while it stays put.

Settings lets you change:
  - the screen size
  - which server HamClock gets its data from, including your own
  - whether it starts when you sign in to Windows
  - whether it keeps running after you close its window, so phones, tablets
    and other computers on your network can show it

If Windows asks whether HamClock may use the network, choose Allow if you
want other devices to show it. HamClock works on this PC either way.

To update, just run a newer installer. Your HamClock setup is kept.
To remove it, use Settings > Apps > Installed apps in Windows. If you used
the installer, that keeps your HamClock setup: to remove it too, delete
%LOCALAPPDATA%\HamClock. The Microsoft Store app's setup goes with it.

Your HamClock setup and logs are in %LOCALAPPDATA%\HamClock\data
  eeprom                     your setup
  diagnostic-log.txt         the log since HamClock started
  diagnostic-log-0.txt       the log from the time before, and so on

While HamClock runs, these pages work in your usual browser. HamClock's
icon next to the clock opens them too:
  http://127.0.0.1:8080/adif.html       upload your ADIF log
  http://127.0.0.1:8080/parks.html      upload your POTA hunted parks CSV
  http://127.0.0.1:8080/antennas.html   set up the antennas widget
If HamClock had to use other ports, use 8090 in place of 8080, and so on.


What is inside
--------------

HamClock.exe                 starts HamClock and shows its window
engine\usr\bin\hamclock-web-*.exe
                             HamClock itself, one for each screen size
engine\usr\bin\hamclock-web.exe
                             a copy of the one in use, so Windows Firewall
                             asks about HamClock just once
engine\usr\bin\msys-*.dll    lets a Unix program run on Windows
engine\usr\bin\sh.exe        used by HamClock to run curl for hams.at and
                             Meshtastic
licenses\                    see licenses\README.txt
