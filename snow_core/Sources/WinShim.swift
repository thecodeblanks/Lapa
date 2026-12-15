import CRT
import WinSDK

// The snow core (Sim, People*, Wind) imports Foundation on the Mac but only takes a clock, the hour of the day,
// an environment lookup and log formatting from it. Like web/Bridge/Shim.swift does for the browser build,
// these stand in for exactly those calls, so the Windows DLL needs no Foundation.

struct Date {
    var timeIntervalSince1970: Double
    init() {
        var ft = FILETIME()
        GetSystemTimePreciseAsFileTime(&ft)
        let t = (UInt64(ft.dwHighDateTime) << 32) | UInt64(ft.dwLowDateTime)   // 100 ns since 1601
        timeIntervalSince1970 = Double(t) / 1e7 - 11_644_473_600
    }
}

/// The hour on the user's clock (the browser build is told it by the page; here Windows knows it).
var webLocalHour: Int {
    get {
        var st = SYSTEMTIME()
        GetLocalTime(&st)
        return Int(st.wHour)
    }
    set {}
}

struct Calendar {
    enum Component { case hour }
    static let current = Calendar()
    func component(_ c: Component, from d: Date) -> Int { webLocalHour }
}

struct ProcessInfo {
    static let processInfo = ProcessInfo()
    var environment: [String: String] { [:] }
}

extension String {
    /// Only for the core's debug logs, which Lapa does not show.
    init(format: String, _ args: Any...) { self = format }
}

// Timing of the wind step (profiling in the Mac app's tests only).
let CLOCK_THREAD_CPUTIME_ID = 0
func clock_gettime_nsec_np(_ id: Int) -> UInt64 { 0 }
