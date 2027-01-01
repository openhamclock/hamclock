# Licenses

HamClock is under the [MIT License](../LICENSE). It includes the following software, fonts and data.

| What | License | Where |
|---|---|---|
| HamClock | [MIT](../LICENSE), [with a note](../ESPHamClock/LICENSE) about backend services | everything not listed below |
| Antenna patterns, David Strickland KR8X | MIT, the same terms, Copyright (c) 2026 | `ESPHamClock/antenna*` |
| wsServer, Davidson Francis | [GPL 3.0 or later](GPL-3.0.txt) | `ESPHamClock/wsServer` |
| Base64 in wsServer, Jouni Malinen, Copyright (c) 2005-2011 | BSD | `ESPHamClock/wsServer/src/base64.cpp` |
| UTF-8 decoder in wsServer | [MIT](utf8-decoder.txt) | `ESPHamClock/wsServer/src/utf8.cpp` |
| Thick lines from Arduino-BlueDisplay, Armin Joachimsmeyer | [GPL 3.0 or later](GPL-3.0.txt) | `ESPHamClock/ArduinoLib/Adafruit_RA8875.cpp` |
| Arduino Time library, Michael Margolis | LGPL 2.1 or later | `ESPHamClock/ArduinoLib/Time.cpp`, `ESPHamClock/ArduinoLib/TimeLib.h`, `ESPHamClock/ArduinoLib/DateStrings.cpp` |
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
| HSV conversion, [Leszek Szary on Stack Overflow](https://stackoverflow.com/questions/3018313) | CC BY-SA | `ESPHamClock/color.cpp` |
| Time zone borders, Natural Earth | public domain | `ESPHamClock/natzones_data.cpp` |

**Programs built with the GPL code above must follow the GPL as a whole when given to others**, although the rest of
HamClock is MIT.

Origin not known: the Moon pictures (`ESPHamClock/moon_imgs.cpp`).

The Windows installer adds the licenses of the programs it brings along, see [windows/licenses](../windows/licenses/README.txt).

When adding code, fonts or data from elsewhere, add a line here and its license text.
