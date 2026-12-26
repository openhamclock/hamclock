HamClock for Windows
====================

This is HamClock @VERSION@. It is not digitally signed, so Windows may warn
you about it when you install it.

Start it from the desktop or the Start menu. The first time, enter your call
sign and location, then click Done.

Press F11 to fill the whole screen with HamClock, and F11 again to go back.

To change the screen size, choose HamClock Settings in the Start menu.

Closing the window stops HamClock. While it runs there is also a HamClock
icon in the notification area, next to the clock. Right-click it for
Settings, the same as in the Start menu, or Quit.

Settings lets you change:
  - the screen size
  - which server HamClock gets its data from, including your own
  - whether it starts when you sign in to Windows
  - whether it keeps running after you close its window, so phones, tablets
    and other computers on your network can show it

If Windows asks whether HamClock may use the network, choose Allow if you
want other devices to show it. HamClock works on this PC either way.

To update, just run a newer installer. Your HamClock setup is kept.
To remove it, use Settings > Apps > Installed apps in Windows.

Your HamClock setup and logs are in %LOCALAPPDATA%\HamClock


What is inside
--------------

HamClock.exe                 starts HamClock and shows its window
engine\usr\bin\hamclock-web-*.exe
                             HamClock itself, one for each screen size
engine\usr\bin\msys-*.dll    lets a Unix program run on Windows
engine\usr\bin\sh.exe        used by HamClock to run curl for hams.at and
                             Meshtastic
licenses\                    see licenses\README.txt
