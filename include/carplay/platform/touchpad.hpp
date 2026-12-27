// The touch surface on the iDrive controller, as a finger on CarPlay's screen (#54).
//
// The controller reports a finger as a gesture: E5.01 fkt 0xC43, 11 bytes: gesture, dx and dy from
// where the finger was put down (12 bit, 0x7FF = 0), state, ..., number of fingers; one every 80 ms.
// One finger that moves far enough becomes a drag that starts in the middle of the picture, so the
// iPhone scrolls lists (with its own glide after a flick), turns pages and moves maps as on a
// touchscreen. A tap, a long press and two fingers do nothing: the controller itself is the key.
//
// A hand on the controller lies on this surface: while it is turned, tilted or pressed, and for
// kKnobMs after, a finger moves nothing, and a drag under way ends.
//
// Pure, no I/O. One thread; the clock is the caller's, in milliseconds.

#ifndef CARPLAY_PLATFORM_TOUCHPAD_HPP
#define CARPLAY_PLATFORM_TOUCHPAD_HPP

#include <stddef.h>
#include <stdint.h>

namespace carplay {
namespace platform {

struct TouchpadGesture {
    uint8_t gesture;
    uint8_t state;
    uint8_t fingers;
    int dx;  // +: right
    int dy;  // as the controller sends it, see kTouchpadDown

    TouchpadGesture() : gesture(0U), state(0U), fingers(0U), dx(0), dy(0) {}
};

static const uint8_t kTouchpadPan = 3U;
static const uint8_t kTouchpadStart = 1U;
static const uint8_t kTouchpadMove = 2U;
static const uint8_t kTouchpadEnd = 4U;

/// Reads a status of 0xC43. False: too short, or it holds no movement of a finger.
inline bool decodeTouchpad(const uint8_t* d, size_t len, TouchpadGesture& out) {
    if (d == NULL || len < 11U) {
        return false;
    }
    const int x = (d[1] << 8) | d[2];
    const int y = (d[3] << 8) | d[4];
    if (d[0] == 0xFFU || x >= 0x0FFF || y >= 0x0FFF) {
        return false;
    }
    out.gesture = d[0];
    out.state = d[5];
    out.fingers = d[10];
    out.dx = x - 0x7FF;
    out.dy = y - 0x7FF;
    return true;
}

class TouchpadDrag {
public:
    static const int kStartUnits = 120;       // of 4096: a resting finger drifts by less
    static const uint32_t kKnobMs = 600U;
    static const uint32_t kLostMs = 400U;     // no report for so long: the finger is gone

    /// What to send for the finger on the screen: nothing, one report, or down and the first move.
    struct Out {
        int n;
        bool down[2];
        int x[2];
        int y[2];
        Out() : n(0) {}
        void add(bool is_down, int px, int py) {
            down[n] = is_down;
            x[n] = px;
            y[n] = py;
            ++n;
        }
    };

    TouchpadDrag() : dragging_(false), blocked_(false), knob_used_(false), knob_ms_(0U), last_ms_(0U),
                     x_(0), y_(0) {}

    bool dragging() const { return dragging_; }

    Out feed(const TouchpadGesture& g, int width, int height, uint32_t now_ms) {
        Out out;
        if (g.gesture != kTouchpadPan) {
            return out;  // a tap is reported beside the pan it was
        }
        if (g.state == kTouchpadStart) {
            blocked_ = false;
        }
        const bool knob = knob_used_ && static_cast<uint32_t>(now_ms - knob_ms_) < kKnobMs;
        if (!knob) {
            knob_used_ = false;
        }
        const bool moves = g.state == kTouchpadStart || g.state == kTouchpadMove;
        if (g.fingers != 1U || knob || width <= 0 || height <= 0 || !moves) {
            blocked_ = moves;  // the rest of this gesture as well: it would jump
            if (dragging_) {
                if (g.state == kTouchpadEnd && g.fingers == 1U && width > 0 && height > 0) {
                    place(g, width, height);
                }
                out = lift();
            }
            return out;
        }
        if (blocked_) {
            return out;
        }
        last_ms_ = now_ms;
        if (!dragging_) {
            if (g.dx * g.dx + g.dy * g.dy < kStartUnits * kStartUnits) {
                return out;
            }
            dragging_ = true;
            out.add(true, width / 2, height / 2);
        }
        place(g, width, height);
        out.add(true, x_, y_);
        return out;
    }

    /// The controller was turned, tilted or pressed.
    Out knobUsed(uint32_t now_ms) {
        knob_used_ = true;
        knob_ms_ = now_ms;
        return stop();
    }

    /// The finger's last report is too old: its end was lost.
    Out tick(uint32_t now_ms) {
        return dragging_ && static_cast<uint32_t>(now_ms - last_ms_) >= kLostMs ? stop() : Out();
    }

    /// Ends the drag where it is; the rest of the gesture does nothing.
    Out stop() {
        blocked_ = true;
        return dragging_ ? lift() : Out();
    }

private:
    Out lift() {
        Out out;
        dragging_ = false;
        out.add(false, x_, y_);
        return out;
    }

    static int within(int v, int extent) {
        const int margin = extent / 50;
        return v < margin ? margin : v > extent - 1 - margin ? extent - 1 - margin : v;
    }

    /// The whole surface is the picture's width; up and down goes half as far again, because the
    /// picture is much wider than high.
    void place(const TouchpadGesture& g, int width, int height) {
        x_ = within(width / 2 + g.dx * width / 4096, width);
        y_ = within(height / 2 + kTouchpadDown * g.dy * height * 3 / (4096 * 2), height);
    }

    static const int kTouchpadDown = 1;  // 1: the controller counts dy towards the driver, as pixels

    bool dragging_;
    bool blocked_;
    bool knob_used_;
    uint32_t knob_ms_;
    uint32_t last_ms_;
    int x_;
    int y_;
};

}  // namespace platform
}  // namespace carplay

#endif  // CARPLAY_PLATFORM_TOUCHPAD_HPP
