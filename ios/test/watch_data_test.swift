// Checks that the watch app takes the same values as HamClock from the server's files. On a Mac:
//   swiftc -parse-as-library Watch/Shared/{WatchSettings,SpaceWeather}.swift Watch/App/Spots.swift \
//       test/watch_data_test.swift -o watch_data_test && ./watch_data_test

@main
enum WatchDataTest {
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

        let air = Activation.parse("""
            #call,Hz,unix,mode,grid,lat,lng,park,org
            N0POO,14258000,1797710436,,EN11wf,41.2151,-96.1611,US-5658,POTA
            broken,line
            GM4LLD/P,3580000,1797711487,AM,IO76,56.79689,-5.00367,GM/WS-001,SOTA
            N0POO,14258100,1797710000,SSB,EN11wf,41.2151,-96.1611,US-5658,POTA
            """)
        precondition(air.map(\.call) == ["GM4LLD/P", "N0POO"] && air[1].megahertz == 14.258 && air[1].mode == "")
        precondition(air[0].program == "SOTA" && air[0].reference == "GM/WS-001")

        precondition(BandSpots.grid(40.7608, -111.891) == "DN40" && BandSpots.grid(-33.9, 151.2) == "QF56")
        precondition(BandSpots.grid(90, 180) == "RR99" && BandSpots.grid(-90, -180) == "AA00")
        let spots = BandSpots.parse("""
            1797711654,DN40FQ,W4LOO,FN13FB,N2EPE,CW,14052512,6
            1797711645,DN40DH,N7MPD,QF56,VK2ABC,FT8,14076285,-14
            1797711645,DN40DH,N7MPD,??,N0GRID,FT8,14076285,-14
            1797711630,DN40DH,N7MPD,DM37LR,W7DRO,FT8,7076286,-22
            1797711630,DN40DH,N7MPD,DM37LR,W7DRO,FT8,9000000,-22
            """, latitude: 40.7608, longitude: -111.891)
        precondition(spots.map(\.band) == ["20", "40"] && spots.map(\.count) == [2, 1])
        precondition(abs(spots[0].farthest - 12900) < 150)          // Salt Lake City to Sydney
        // HamClock's home location, as get_de.txt gives it, on to the watch
        let de = "DE_lat        40.76 deg\nDE_lng        -111.89 deg\nDE_grid       DN40bs\n"
        precondition(WatchSettings.home(fromDE: de) == [40.76, -111.89])
        precondition(WatchSettings.home(fromDE: "DE_lat 95 deg\nDE_lng 0 deg") == nil)
        precondition(WatchSettings.home(fromDE: "DX_lat 40 deg\nDX_lng 0 deg") == nil)
        var settings = WatchSettings(context: [:])
        precondition(settings.home == nil && settings.context["watch_home"] == nil)
        settings.home = [40.76, -111.89]
        precondition(WatchSettings(context: settings.context) == settings)
        precondition(WatchSettings(context: ["watch_home": [91.0, 0.0]]).home == nil)

        print("ok")
    }
}
