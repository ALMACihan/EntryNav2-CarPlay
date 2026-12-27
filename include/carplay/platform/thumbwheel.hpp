// Derived from EntryNav2-Android-Auto 1.2.0-rc.7 platform/thumbwheel.hpp.
// Copyright (c) 2026 Jiraiya43 - EntryNav2 (EntryEvo) Android Auto
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
//
// The steering wheel's thumbwheel (the "roller") for the phone's music the car plays: one turn,
// one track (#49, #75).
//
// What the car's files show (HmiMain3D of software 202111011321) and what the cars send:
//   * ControlElementsMFL 0x15.02 fkt 0xC30 RotarySteps, one byte: 0x7F at rest and 0xFF no
//     information, both ignored; below 0x7F, 0x7F - value steps one way; above, value - 0x7F steps
//     the other (CHmiControlElementsMFLController::onRotaryStepsStatus). With Bluetooth audio or a
//     USB stick, iDrive's skip menu on the cluster takes a value below 0x7F as the next track and
//     one above as the previous (CICUSBSkipController::onButtonCustomDelegate).
//   * iDrive gives each turn to the menu the cluster shows; with none, it opens the current
//     source's for 4 s (CHmiInstrumentClusterApp::onICControllerEvent). While the car plays the
//     phone's music it takes it for CarPlay's, whose menu does nothing with a turn: the track is
//     ours to change.
//   * A list to scroll opens on the cluster only from the wheel's phone button (0x400), MODE
//     (0x513) or voice key (0x512), or during a call. The turns are the list's then, and so is the
//     press that picks from it. It closes by itself some time after the last turn, press or phone
//     key (CHmiInstrumentClusterApp::showMenu): the phone's after 4 s, the call's 3 s, MODE's 10 s
//     (or 2 s, which list a car shows is not known); the voice menu when the speech ends, which we
//     do not see, so 12 s. A turn after that never opens it again (#75).
//   * The car's clock and ours differ a little: a turn within kMarginMs after the closing changes no
//     track, but it does not count as an input to the list either, or trying to skip would keep it
//     "open".
//   * One turn of the wheel comes as several statuses, with rests between them (7d, 7f, 7e, 7f
//     within 300 ms): the track changes at the first, and again only once the wheel has been still
//     for kStillMs.
//
// Pure, no I/O. One thread; the clock is the caller's, in milliseconds (compared with wrap-around).

#ifndef CARPLAY_PLATFORM_THUMBWHEEL_HPP
#define CARPLAY_PLATFORM_THUMBWHEEL_HPP

#include <stdint.h>

namespace carplay {
namespace platform {

static const uint16_t kMflTelephoneFkt = 0x400U;
static const uint16_t kMflPttFkt = 0x512U;
static const uint16_t kMflModeFkt = 0x513U;
static const uint16_t kMflRotaryStepsFkt = 0xC30U;
static const uint16_t kMflRotaryPressFkt = 0xC31U;

class Thumbwheel {
public:
    static const uint32_t kStillMs = 400U;
    static const uint32_t kPhoneListMs = 4000U;
    static const uint32_t kCallListMs = 3000U;
    static const uint32_t kModeListMs = 10000U;
    static const uint32_t kVoiceListMs = 12000U;
    static const uint32_t kMarginMs = 500U;

    /// What a status means for the phone. Only kNext and kPrevious change a track.
    enum Reading {
        kOther = 0,     // not a turn, and not a press that belongs to the cluster
        kRest,          // 0x7F
        kNoInformation, // 0xFF
        kNext,
        kPrevious,
        kSameTurn,      // more of a turn that was already read
        kList,          // a turn or press for the list on the cluster
        kCall           // a turn or press during a call
    };

    Thumbwheel() : turned_(false), list_(false), turned_ms_(0U), list_ms_(0U), open_ms_(0U) {}

    /// A status of the steering wheel (0x15.02), every one in order. call: a phone call runs.
    Reading status(uint16_t fkt, uint8_t value, bool call, uint32_t now_ms) {
        const bool turn = fkt == kMflRotaryStepsFkt && value != 0x7FU && value != 0xFFU;
        const bool press = fkt == kMflRotaryPressFkt && value == 1U;
        const uint32_t idle = static_cast<uint32_t>(now_ms - list_ms_);
        if (list_ && idle >= open_ms_ + kMarginMs) {
            list_ = false;
        }
        const uint32_t opened = value != 1U ? 0U
                                : fkt == kMflTelephoneFkt ? kPhoneListMs
                                : fkt == kMflModeFkt      ? kModeListMs
                                : fkt == kMflPttFkt       ? kVoiceListMs
                                                          : 0U;
        if (opened != 0U) {
            list_ = true;
            list_ms_ = now_ms;
            open_ms_ = opened;
        } else if (call && (turn || press)) {
            list_ = true;
            list_ms_ = now_ms;
            open_ms_ = kCallListMs;
        } else if (list_ && idle < open_ms_ &&
                   (turn || press || (fkt == kMflTelephoneFkt && value == 0U))) {
            list_ms_ = now_ms;
        }
        if (press) {
            return call ? kCall : list_ ? kList : kOther;
        }
        if (!turn) {
            return fkt != kMflRotaryStepsFkt ? kOther : value == 0x7FU ? kRest : kNoInformation;
        }
        const bool same_turn =
            turned_ && static_cast<uint32_t>(now_ms - turned_ms_) < kStillMs;
        turned_ = true;
        turned_ms_ = now_ms;
        if (list_) {
            return call ? kCall : kList;
        }
        if (same_turn) {
            return kSameTurn;
        }
        return value < 0x7FU ? kNext : kPrevious;
    }

private:
    bool turned_;
    bool list_;
    uint32_t turned_ms_;  // the last turn's status
    uint32_t list_ms_;    // the last input to the cluster's list
    uint32_t open_ms_;    // how long the cluster keeps this list open after it
};

}  // namespace platform
}  // namespace carplay

#endif  // CARPLAY_PLATFORM_THUMBWHEEL_HPP
