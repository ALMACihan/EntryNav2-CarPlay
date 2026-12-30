#include "carplay/platform/menu_gate.hpp"

#ifndef _WIN32
#include <unistd.h>
#endif

#include "carplay/platform/net_compat.hpp"

namespace carplay {
namespace platform {

bool waitForMissingMenu() {
#ifdef _WIN32
    return false;
#else
    MenuGate gate;
    for (;;) {
        const MenuGate::Result r =
            gate.step(monotonicMillis(), idriveAppSystem(), otherProcessRunning("carplayd"));
        if (r != MenuGate::kWait) {
            return r == MenuGate::kStart;
        }
        sleep(1U);
    }
#endif
}

}  // namespace platform
}  // namespace carplay
