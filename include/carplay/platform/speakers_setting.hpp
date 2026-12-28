#ifndef CARPLAY_PLATFORM_SPEAKERS_SETTING_HPP
#define CARPLAY_PLATFORM_SPEAKERS_SETTING_HPP

// Whether CarPlay's sound is played by the car itself ("Car speakers"). One answer for carplayd,
// which sets its audio up from it at start, and for the iDrive plugin, which shows it in the menu.

#include <string>

#include "carplay/platform/file_util.hpp"
#include "carplay/platform/service_contract.hpp"

namespace carplay {
namespace platform {

enum SpeakersSetting {
    kSpeakersOff = 0,     // the iPhone keeps its sound on the car's Bluetooth
    kSpeakersTicked = 1,  // menu "Car speakers"
    // Menu "Wireless dongle" with "Car speakers" unticked. A dongle is the CarPlay accessory for the
    // iPhone and sends calls and music through CarPlay only, whatever we offer: with the sound left
    // on Bluetooth a call was silent and the other person heard a growl (car log of 2026-12-24).
    // Other dongles leave calls on the car's Bluetooth, where they work (#66): then the driver unticks
    // "Car speakers".
    kSpeakersForDongle = 2
};

/// Menu "Wireless dongle", whatever "Car speakers" says.
inline bool wirelessDongleTicked(const std::string& data_dir) {
    return pathExists(joinPath(data_dir, contract::kDongleFlagName));
}

inline SpeakersSetting carSpeakersSetting(const std::string& data_dir) {
    if (pathExists(joinPath(data_dir, contract::kSpeakersFlagName))) {
        return kSpeakersTicked;
    }
    if (wirelessDongleTicked(data_dir) &&
        !pathExists(joinPath(data_dir, contract::kSpeakersRefusedName))) {
        return kSpeakersForDongle;
    }
    return kSpeakersOff;
}

/// Menu "Car speakers" was pressed. Returns whether they are on now.
inline bool toggleCarSpeakers(const std::string& data_dir) {
    const std::string ticked = joinPath(data_dir, contract::kSpeakersFlagName);
    const std::string refused = joinPath(data_dir, contract::kSpeakersRefusedName);
    if (carSpeakersSetting(data_dir) != kSpeakersOff) {
        removeFile(ticked);
        if (wirelessDongleTicked(data_dir)) {
            writeFileAtomic(refused, NULL, 0U);  // or the dongle turns them on again
        }
    } else {
        writeFileAtomic(ticked, NULL, 0U);
        removeFile(refused);
    }
    return carSpeakersSetting(data_dir) != kSpeakersOff;
}

}  // namespace platform
}  // namespace carplay

#endif  // CARPLAY_PLATFORM_SPEAKERS_SETTING_HPP
