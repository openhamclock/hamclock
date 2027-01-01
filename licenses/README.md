# Licenses

HamClock is under the [MIT License](../LICENSE). This folder covers the software, fonts and data of others in
`ESPHamClock/`, which the platforms share, and the picture the iOS app uses instead of one of them.

What a platform adds of its own belongs with that platform: see [windows/licenses](../windows/licenses/README.txt), and
[linux/build.sh](../linux/build.sh) for libgpiod. `android/`, `pebble/`, `vega/` and `wasm/` have not been checked yet.

## What HamClock includes

Rows marked "not iOS" are not in the iOS app.

| What | License | Where |
|---|---|---|
| HamClock | [MIT](../LICENSE), [with a note](../ESPHamClock/LICENSE) about backend services | everything not listed below |
| Antenna patterns, David Strickland KR8X | MIT, the same terms, Copyright (c) 2026 | `ESPHamClock/antenna*` |
| wsServer, Davidson Francis (not iOS) | [GPL 3.0 or later](GPL-3.0.txt) | `ESPHamClock/wsServer` |
| Base64 in wsServer, Jouni Malinen, Copyright (c) 2005-2011 (not iOS) | BSD | `ESPHamClock/wsServer/src/base64.cpp` |
| UTF-8 decoder in wsServer (not iOS) | [MIT](utf8-decoder.txt) | `ESPHamClock/wsServer/src/utf8.cpp` |
| Thick lines from Arduino-BlueDisplay, Armin Joachimsmeyer (not iOS) | [GPL 3.0 or later](GPL-3.0.txt) | `ESPHamClock/ArduinoLib/Adafruit_RA8875.cpp` |
| Mouse and touch search, based on evtest, Vojtech Pavlik, Copyright (c) 1999-2000 (not iOS) | [GPL 2.0 or later](GPL-2.0.txt) | `ESPHamClock/ArduinoLib/Adafruit_RA8875.cpp` |
| Adafruit BME280 driver | [BSD 3-Clause](Adafruit-BME280.txt) | `ESPHamClock/ArduinoLib/Adafruit_BME280.*` |
| Adafruit LTR329 and MCP23X17 drivers | [BSD 3-Clause](Adafruit-LTR329-MCP23X17.txt) | `ESPHamClock/ArduinoLib/Adafruit_LTR329*`, `ESPHamClock/ArduinoLib/Adafruit_MCP23X17.*` |
| Adafruit RA8875 interface | [BSD 3-Clause](Adafruit-RA8875.txt) | `ESPHamClock/ArduinoLib/Adafruit_RA8875.*` |
| Adafruit GFX font format | [BSD 2-Clause](Adafruit-GFX.txt) | `ESPHamClock/ArduinoLib/gfxfont.h` |
| Adafruit Sensor, The Android Open Source Project, Copyright (C) 2008 | [Apache 2.0](Apache-2.0.txt) | `ESPHamClock/ArduinoLib/Adafruit_Sensor.h` |
| I2CDriver, James Bowman | [BSD 3-Clause](I2CDriver.txt) | `ESPHamClock/ArduinoLib/i2cdriver.*` |
| Courier Prime Sans font | [SIL OFL 1.1](Courier-Prime-Sans.txt) | `ESPHamClock/ArduinoLib/CourierPrimeSans6.cpp` |
| Germano font, from Google's Open Sans Condensed | [Apache 2.0](Apache-2.0.txt), [notice](Germano.txt) | `ESPHamClock/Germano-*.cpp` |
| Plan 13 satellite orbits, Mark VandeWettering | [BSD 2-Clause](Plan13.txt) | `ESPHamClock/P13.*` |
| Star list from d3-celestial, Olaf Frohn | [BSD 3-Clause](d3-celestial.txt) | `ESPHamClock/stars.h` |
| QR Code generator, Project Nayuki | [MIT](qrcodegen.txt) | `ESPHamClock/qrcodegen.*` |
| Point in polygon test, Wm. Randolph Franklin | [MIT-style](pnpoly.txt) | `ESPHamClock/zones.cpp` |
| stb_image_write, Sean Barrett | [MIT](stb_image_write.txt) | `ESPHamClock/stb_image_write.h` |
| zlib | [zlib](zlib.txt) | `ESPHamClock/zlib-hc` |
| Nearest point search (not iOS), inspired by [Rosetta Code](https://rosettacode.org/wiki/K-d_tree) | [GNU FDL 1.3](GFDL-1.3.txt) | `ESPHamClock/kd3tree.cpp` |
| HSV conversion (not iOS), [Leszek Szary on Stack Overflow](https://stackoverflow.com/questions/3018313) | [CC BY-SA 4.0](CC-BY-SA-4.0.txt) | `ESPHamClock/color.cpp` |
| Bit count (not iOS), [Matt Howells on Stack Overflow](https://stackoverflow.com/a/109025) and Stanford Bit Twiddling Hacks | [CC BY-SA 4.0](CC-BY-SA-4.0.txt), and public domain | `ESPHamClock/HamClock.h` |
| X11 clipboard (not iOS), [x11user on Stack Overflow](https://stackoverflow.com/a/44992938) | [CC BY-SA 3.0](CC-BY-SA-3.0.txt) | `ESPHamClock/ArduinoLib/Adafruit_RA8875.cpp` |
| Moon picture on iOS, NASA/GSFC/Arizona State University, from the [CGI Moon Kit](https://svs.gsfc.nasa.gov/4720) | [NASA media guidelines](https://www.nasa.gov/nasa-brand-center/images-and-media/) | `ios/HamClock/Engine/hc_ios_moon.cpp` |
| Moon picture elsewhere (not iOS), Lick Observatory, by way of XEphem | terms unclear, see below | `ESPHamClock/moon_imgs.cpp` |
| Time zone borders, Natural Earth | public domain | `ESPHamClock/natzones_data.cpp` |

**Programs built with the GPL code above must follow the GPL as a whole when given to others**, although the rest of
HamClock is MIT. That does not apply to the iOS app, which has none of it.

The Lick Observatory [asks for written permission](https://publications.ucolick.org/photo/permissions.html) to use its
photographs, and we know of none for this one. The NASA picture could replace it on the other platforms too.

## The iOS app has no GPL code

The iPhone and iPad app contains **no GPL, LGPL or GNU FDL code, and no code from Stack Overflow** (CC BY-SA), because those
terms don't suit the App Store. Where the other platforms use such code, the iOS app has its own:

| Other platforms | iOS app |
|---|---|
| wsServer (GPL) | `ios/HamClock/Engine/hc_ios_ws.cpp` |
| Thick lines from Arduino-BlueDisplay (GPL) | `ios/HamClock/Engine/hc_ios_line.cpp` |
| Mouse and touch search from evtest (GPL) | left out, it is for the Linux framebuffer |
| HSV conversion from Stack Overflow | `ios/HamClock/Engine/hc_ios_color.cpp` |
| Bit count from Stack Overflow | the compiler's own, in `ESPHamClock/HamClock.h` |
| X11 clipboard from Stack Overflow | left out, it is for X11 |
| Nearest point search from Rosetta Code (GNU FDL) | `ios/HamClock/Engine/hc_ios_nearest.cpp` |
| Moon picture from Lick Observatory | NASA's, `ios/HamClock/Engine/hc_ios_moon.cpp` |

`ESPHamClock/ontheair.cpp` links to Stack Overflow only to explain a hash, which is Dan Bernstein's djb2.
The app's own list is `ios/HamClock/Licenses.txt`, shown on its Licenses page. Keep it and this list up to date together.

## Adding something

When adding code, fonts or data from elsewhere, add a line here and its license text. If it is GPL, LGPL,
GNU FDL or from Stack Overflow, leave it out of the iOS app.
