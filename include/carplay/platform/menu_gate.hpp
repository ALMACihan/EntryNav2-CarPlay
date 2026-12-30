#ifndef CARPLAY_PLATFORM_MENU_GATE_HPP
#define CARPLAY_PLATFORM_MENU_GATE_HPP

// Starting CarPlay on a head unit whose iDrive cannot show our menu (#58, #97, #110).
//
// iDrive loads added apps only when BMW's own app system is on in the head unit's coding. Where it is
// off nothing starts carplayd and nobody can choose USB. The service then starts it (--without-menu).
// Where the menu can load, the menu stays the only one that starts CarPlay: the service ends without
// having touched anything.

#include <stdint.h>

#include "carplay/platform/compat_check.hpp"

namespace carplay {
namespace platform {

class MenuGate {
public:
    enum Result { kWait, kStart, kLeave };

    /// iDrive loads the menu 10 to 13 s after the boot (24 starts of an F20). Until this uptime a
    /// missing app system can still be one that is on its way.
    static const int64_t kSettledUptimeMs = 45000;
    /// The app system has to be missing this long without a break, also after iDrive restarted.
    static const int64_t kOffMs = 10000;
    /// iDrive cannot be read: without knowing, nothing is started.
    static const int64_t kGiveUpMs = 300000;

    MenuGate() : begun_ms_(-1), off_since_ms_(-1) {}

    /// `uptime_ms`: monotonic. `other_carplayd`: one runs already, whoever started it.
    Result step(int64_t uptime_ms, IdriveAppSystem apps, bool other_carplayd) {
        if (begun_ms_ < 0) {
            begun_ms_ = uptime_ms;
        }
        if (apps == kIdriveAppsOn || other_carplayd) {
            return kLeave;
        }
        if (apps != kIdriveAppsOff) {
            off_since_ms_ = -1;
            return uptime_ms - begun_ms_ >= kGiveUpMs ? kLeave : kWait;
        }
        if (off_since_ms_ < 0) {
            off_since_ms_ = uptime_ms;
        }
        return uptime_ms >= kSettledUptimeMs && uptime_ms - off_since_ms_ >= kOffMs ? kStart : kWait;
    }

private:
    int64_t begun_ms_;
    int64_t off_since_ms_;
};

/// Blocks until MenuGate has decided. True: start CarPlay.
bool waitForMissingMenu();

}  // namespace platform
}  // namespace carplay

#endif  // CARPLAY_PLATFORM_MENU_GATE_HPP
