// Checks that SpaceWeather takes the same values as HamClock (spacewx.cpp) from the server's files. On a Mac:
//   swiftc -parse-as-library Watch/Shared/WatchSettings.swift Watch/App/SpaceWeather.swift \
//       test/space_weather_test.swift -o space_weather_test && ./space_weather_test

@main
enum SpaceWeatherTest {
    static func main() {
        let hf = ["HF,80m-40m,day,Fair", "HF,30m-20m,day,Good", "HF,17m-15m,day,Poor", "HF,12m-10m,day,Poor",
                  "HF,80m-40m,night,Good", "HF,30m-20m,night,Fair", "HF,17m-15m,night,Poor", "HF,12m-10m,night,Poor"]
        let w = SpaceWeather(
            flux: (0..<99).map(String.init),                            // three a day, today's last is [89]
            sunspots: ["2026 12 18 54", "2026 12 19 55"],
            kp: (0..<72).map { $0 == 55 ? "2.33" : $0 == 60 ? "5.00" : $0 > 63 ? "8.00" : $0 == 57 ? "-1" : "1.00" },
            xray: ["2026  12 19  1839   00000  00000     4.69e-09    2.40e-06"],
            storms: ["R  0 1 1 1", "S  0 0 0 0", "G  2 0 1 1"],
            hamqsl: ["# HamQSL", "SOLAR,muf,,NoRpt"] + hf)
        precondition(w.flux == 89 && w.sunspots == 55 && w.kp == 2.33 && w.kpForecast == 5)
        precondition(w.xrayClass == "C2.4" && w.storms == "R0 S0 G2")
        precondition(w.bands?.first == .init(name: "80-40", day: "Fair", night: "Good") && w.bands?.count == 4)

        // short or broken files give nothing, not wrong numbers
        let bad = SpaceWeather(flux: ["100"], sunspots: ["<html>"], kp: ["1"], xray: ["2026 12 19 1839 0 0 -1.00e+05 -1.00e+05"],
                               storms: ["R 0"], hamqsl: Array(hf.dropLast()))
        precondition(bad.isEmpty && bad.xrayClass == nil)
        print("ok")
    }
}
