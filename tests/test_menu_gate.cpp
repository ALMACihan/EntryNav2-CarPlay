#include "carplay/platform/menu_gate.hpp"

#include "test_support.hpp"

namespace plat = carplay::platform;
typedef plat::MenuGate Gate;

namespace {

/// Steps once a second from `from_s` on; the second at which the gate decided, or -1.
int decide(Gate& gate, int from_s, int to_s, plat::IdriveAppSystem apps, Gate::Result& r) {
    for (int s = from_s; s <= to_s; ++s) {
        r = gate.step(s * 1000LL, apps, false);
        if (r != Gate::kWait) {
            return s;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE(menuGateLeavesTheStartToTheMenu) {
    Gate gate;
    Gate::Result r = Gate::kWait;
    // iDrive is up before its app system is.
    CHECK_EQ(-1, decide(gate, 3, 5, plat::kIdriveAppsUnknown, r));
    CHECK_EQ(-1, decide(gate, 6, 44, plat::kIdriveAppsOff, r));
    CHECK_EQ(45, decide(gate, 45, 60, plat::kIdriveAppsOn, r));
    CHECK_EQ(static_cast<int>(Gate::kLeave), static_cast<int>(r));
}

TEST_CASE(menuGateStartsWhereNoMenuCanLoad) {
    Gate gate;
    Gate::Result r = Gate::kWait;
    CHECK_EQ(45, decide(gate, 6, 300, plat::kIdriveAppsOff, r));
    CHECK_EQ(static_cast<int>(Gate::kStart), static_cast<int>(r));
}

TEST_CASE(menuGateWaitsAgainAfterIdriveRestarted) {
    Gate gate;
    Gate::Result r = Gate::kWait;
    CHECK_EQ(-1, decide(gate, 6, 40, plat::kIdriveAppsOff, r));
    CHECK_EQ(-1, decide(gate, 41, 50, plat::kIdriveAppsUnknown, r));
    CHECK_EQ(61, decide(gate, 51, 300, plat::kIdriveAppsOff, r));
    CHECK_EQ(static_cast<int>(Gate::kStart), static_cast<int>(r));
}

TEST_CASE(menuGateNeverStartsWithoutKnowing) {
    Gate gate;
    Gate::Result r = Gate::kWait;
    CHECK_EQ(303, decide(gate, 3, 1000, plat::kIdriveAppsUnknown, r));
    CHECK_EQ(static_cast<int>(Gate::kLeave), static_cast<int>(r));
}

TEST_CASE(menuGateLeavesARunningCarPlayAlone) {
    Gate gate;
    CHECK_EQ(static_cast<int>(Gate::kLeave),
             static_cast<int>(gate.step(100000, plat::kIdriveAppsOff, true)));
}

int main() {
    return test_support::runAll("test_menu_gate");
}
