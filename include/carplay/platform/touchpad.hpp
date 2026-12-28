// The touch surface on the iDrive controller, as a finger on CarPlay's screen (#54).
//
// The controller reports a finger as a gesture: E5.01 fkt 0xC43, 11 bytes: gesture, dx and dy from
// where the finger was put down (12 bit, 0x7FF = 0), state, ..., number of fingers; one every 80 ms.
// One finger that moves far enough becomes a drag that starts in the middle of the picture, so the
// iPhone scrolls lists (with its own glide after a flick), turns pages and moves maps as on a
// touchscreen. A tap and a long press do nothing: the controller itself is the key.
//
// Two fingers going apart or together are gestures of their own (5 and 6). Byte 7 is how far apart they
// are, in percent of where they began (seen on an F20, #54: 100 to 254, and 100 to 21), and two fingers
// on the picture do the same. They stand one above the other, right of the middle: side by side the left
// one was on the suggestions of Apple Maps and started a route.
//
// Twelve reports a second look jerky, so the finger on the picture goes from one place to the next in
// steps of kStepMs. A finger that swipes sideways stops at the rim of the small surface before it is
// lifted (F20, #54); the iPhone takes that for a change of mind and puts the page back. So the finger on
// the picture is still moving, always equally fast, when a quick sideways swipe ends.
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
    uint8_t scale;  // of a zoom: percent
    int dx;  // +: right
    int dy;  // +: up, away from the driver (iDrive turns it round too; not checked in a car yet)

    TouchpadGesture() : gesture(0U), state(0U), fingers(0U), scale(100U), dx(0), dy(0) {}
};

static const uint8_t kTouchpadPan = 3U;
static const uint8_t kTouchpadSpread = 5U;  // zoom in
static const uint8_t kTouchpadPinch = 6U;   // zoom out
static const uint8_t kTouchpadStart = 1U;
static const uint8_t kTouchpadMove = 2U;
static const uint8_t kTouchpadEnd = 4U;

inline bool isTouchpadZoom(uint8_t gesture) {
    return gesture == kTouchpadSpread || gesture == kTouchpadPinch;
}

/// Reads a status of 0xC43. False: too short, or it holds no movement of a finger.
inline bool decodeTouchpad(const uint8_t* d, size_t len, TouchpadGesture& out) {
    if (d == NULL || len < 11U) {
        return false;
    }
    const int x = (d[1] << 8) | d[2];
    const int y = (d[3] << 8) | d[4];
    const bool no_place = x >= 0x0FFF || y >= 0x0FFF;
    if (d[0] == 0xFFU || (no_place && !isTouchpadZoom(d[0]))) {
        return false;
    }
    out.gesture = d[0];
    out.state = d[5];
    out.fingers = d[10];
    out.scale = d[7];
    out.dx = no_place ? 0 : x - 0x7FF;
    out.dy = no_place ? 0 : y - 0x7FF;
    return true;
}

class TouchpadDrag {
public:
    static const int kStartUnits = 120;       // of 4096: a resting finger drifts by less
    static const uint32_t kKnobMs = 600U;
    static const uint32_t kStepMs = 16U;      // call tick() this often while dragging()
    static const uint32_t kSmoothMs = 64U;    // to the reported place; the next report comes after 80
    static const uint32_t kSwipeMs = 800U;    // a sideways swipe takes no longer, a map drag may
    static const int kSwipeUnits = 400;       // and goes at least so far
    static const uint32_t kSwipeOutMs = 64U;  // its last way, a twelfth of the picture
    static const uint32_t kLostMs = 400U;     // no report for so long: the finger is gone
    static const int kZoomClear = 10;         // percent: from here on a spread or a pinch is one
    // Two fingers that rest report nothing, for 3 s in #54, and their end comes after it.
    static const uint32_t kZoomLostMs = 5000U;

    /// What to send: nothing, one report, or down and the first move. A report holds one finger, or
    /// for a zoom two: y and second_y, one above the other.
    struct Out {
        int n;
        bool two;
        bool down[2];
        int x[2];
        int y[2];
        int second_y[2];
        Out() : n(0), two(false) {}
        void add(bool is_down, int px, int py, int py2 = -1) {
            two = py2 >= 0;
            second_y[n] = py2;
            down[n] = is_down;
            x[n] = px;
            y[n] = py;
            ++n;
        }
    };

    TouchpadDrag()
        : dragging_(false), zooming_(false), ending_(false), blocked_(false), cut_(false), knob_used_(false),
          half_(0), zoom_base_(0), zoom_from_(0), knob_ms_(0U), last_ms_(0U), start_ms_(0U), from_ms_(0U),
          way_ms_(0U), x_(0), y_(0), from_x_(0), from_y_(0), from_half_(0), to_x_(0), to_y_(0),
          to_half_(0), least_dx_(0), most_dx_(0) {}

    /// A finger, or two, are on the picture.
    bool dragging() const { return dragging_ || zooming_; }

    Out feed(const TouchpadGesture& g, int width, int height, uint32_t now_ms) {
        Out out;
        if (ending_ && (isTouchpadZoom(g.gesture) || g.gesture == kTouchpadPan)) {
            out = lift();  // the next gesture is there already
            blocked_ = g.state != kTouchpadStart;
            begin(now_ms);
            return out;
        }
        if (isTouchpadZoom(g.gesture)) {
            return zoom(g, width, height, now_ms);
        }
        if (zooming_ && g.gesture == kTouchpadPan && g.state == kTouchpadStart && g.fingers == 1U) {
            out = lift();  // a new finger: the end of the zoom was lost
            blocked_ = false;
            begin(now_ms);
            return out;
        }
        if (g.gesture != kTouchpadPan || zooming_) {
            return out;  // a tap is reported beside the pan it was
        }
        if (g.state == kTouchpadStart) {
            blocked_ = false;
            begin(now_ms);
        }
        const bool knob = knob_used_ && static_cast<uint32_t>(now_ms - knob_ms_) < kKnobMs;
        if (!knob) {
            knob_used_ = false;
        }
        const bool moves = g.state == kTouchpadStart || g.state == kTouchpadMove;
        if (g.fingers != 1U || knob || width <= 0 || height <= 0 || !moves) {
            blocked_ = moves;  // the rest of this gesture as well: it would jump
            if (dragging_) {
                if (g.state == kTouchpadEnd && g.fingers == 1U && !knob && width > 0 && height > 0) {
                    return finish(g, width, height, now_ms);
                }
                out = lift();
            }
            return out;
        }
        if (blocked_) {
            return out;
        }
        last_ms_ = now_ms;
        least_dx_ = g.dx < least_dx_ ? g.dx : least_dx_;
        most_dx_ = g.dx > most_dx_ ? g.dx : most_dx_;
        if (!dragging_) {
            if (g.dx * g.dx + g.dy * g.dy < kStartUnits * kStartUnits) {
                return out;
            }
            dragging_ = true;
            x_ = width / 2;
            y_ = height / 2;
            out.add(true, x_, y_);
        }
        place(g, width, height);
        go(now_ms, kSmoothMs);
        step(now_ms, out);
        return out;
    }

    /// The controller was turned, tilted or pressed.
    Out knobUsed(uint32_t now_ms) {
        knob_used_ = true;
        knob_ms_ = now_ms;
        return stop();
    }

    /// The next step to the reported place. Lifts the finger when its last report is too old: the end
    /// was lost.
    Out tick(uint32_t now_ms) {
        Out out;
        if (!dragging()) {
            return out;
        }
        if (static_cast<uint32_t>(now_ms - last_ms_) >= (zooming_ ? kZoomLostMs : kLostMs)) {
            return stop();
        }
        step(now_ms, out);
        return out;
    }

    /// Ends the drag where it is; the rest of the gesture does nothing.
    Out stop() {
        blocked_ = true;
        cut_ = cut_ || zooming_;
        return dragging() ? lift() : Out();
    }

private:
    void begin(uint32_t now_ms) {
        start_ms_ = now_ms;
        least_dx_ = most_dx_ = 0;
        cut_ = false;
    }

    Out lift() {
        Out out;
        if (zooming_) {
            out.add(false, x_, y_ - half_, y_ + half_);
        } else {
            out.add(false, x_, y_);
        }
        dragging_ = false;
        zooming_ = false;
        ending_ = false;
        way_ms_ = 0U;
        return out;
    }

    /// From where the finger is on the picture to to_, in `way_ms`. The first step is due at once.
    void go(uint32_t now_ms, uint32_t way_ms) {
        from_x_ = x_;
        from_y_ = y_;
        from_half_ = half_;
        from_ms_ = now_ms - kStepMs;
        way_ms_ = way_ms;
    }

    void step(uint32_t now_ms, Out& out) {
        if (way_ms_ == 0U) {
            return;
        }
        const uint32_t gone = static_cast<uint32_t>(now_ms - from_ms_);
        const int part = static_cast<int>(gone < way_ms_ ? gone : way_ms_);
        const int all = static_cast<int>(way_ms_);
        const int px = from_x_ + (to_x_ - from_x_) * part / all;
        const int py = from_y_ + (to_y_ - from_y_) * part / all;
        const int half = from_half_ + (to_half_ - from_half_) * part / all;
        const bool moved = px != x_ || py != y_ || (zooming_ && half != half_);
        x_ = px;
        y_ = py;
        half_ = half;
        if (part == all) {
            way_ms_ = 0U;
            if (ending_) {
                out = lift();
                return;
            }
        }
        if (moved && zooming_) {
            out.add(true, x_, y_ - half_, y_ + half_);
        } else if (moved) {
            out.add(true, x_, y_);
        }
    }

    /// The finger was lifted: to its last place and off the picture.
    Out finish(const TouchpadGesture& g, int width, int height, uint32_t now_ms) {
        place(g, width, height);
        const int side = g.dx < 0 ? -1 : 1;
        const int far = side * g.dx;
        const int most = side < 0 ? -least_dx_ : most_dx_;
        const int up = g.dy < 0 ? -g.dy : g.dy;
        uint32_t way_ms = 2U * kStepMs;
        // Not when the finger was on its way back.
        if (far >= kSwipeUnits && far > 2 * up && far * 4 >= most * 3 &&
            static_cast<uint32_t>(now_ms - start_ms_) <= kSwipeMs) {
            to_x_ = x_ + side * width / 12;
            if (side * (to_x_ - (width / 2 + g.dx * width / 4096)) < 0) {
                to_x_ = width / 2 + g.dx * width / 4096;
            }
            to_x_ = within(to_x_, width, width / 50);
            way_ms = kSwipeOutMs;
        } else if (to_x_ == x_ && to_y_ == y_) {
            return lift();
        }
        ending_ = true;
        last_ms_ = now_ms;
        Out out;
        go(now_ms, way_ms);
        step(now_ms, out);
        return out;
    }

    Out zoom(const TouchpadGesture& g, int width, int height, uint32_t now_ms) {
        const bool moves = g.state == kTouchpadStart || g.state == kTouchpadMove;
        const bool knob = knob_used_ && static_cast<uint32_t>(now_ms - knob_ms_) < kKnobMs;
        cut_ = g.state == kTouchpadMove && (cut_ || knob);
        if (dragging_ || !moves || knob || width <= 0 || height <= 0) {
            zoom_from_ = 0;
            blocked_ = true;  // one finger left over is no drag
            return dragging() ? lift() : Out();
        }
        blocked_ = true;
        last_ms_ = now_ms;
        const int least = height / 24;
        const int most = height * 2 / 5;
        Out out;
        if (!zooming_) {
            const int scale = g.scale;
            if (cut_ && scale > 0) {
                zoom_from_ = scale;  // the rest of a zoom: from here on
            } else if (g.state == kTouchpadStart || zoom_from_ == 0) {
                zoom_from_ = 100;
            }
            cut_ = false;
            // The car calls some spreads a pinch at first (#54). The fingers are put down once the way
            // is clear: close together to spread, far apart to pinch, so that there is room to move.
            const bool apart = scale * 100 >= zoom_from_ * (100 + kZoomClear);
            if (!apart && scale * 100 > zoom_from_ * (100 - kZoomClear)) {
                return out;
            }
            zooming_ = true;
            x_ = width * 13 / 20;
            y_ = height / 2;
            half_ = apart ? most * 100 / 255 : most;
            zoom_base_ = half_ * 100 / zoom_from_;
            zoom_from_ = 0;
            to_x_ = x_;
            to_y_ = y_;
            out.add(true, x_, y_ - half_, y_ + half_);
        }
        const int want = zoom_base_ * g.scale / 100;
        to_half_ = want < least ? least : want > most ? most : want;
        go(now_ms, kSmoothMs);
        step(now_ms, out);
        return out;
    }

    static int within(int v, int extent, int margin) {
        return v < margin ? margin : v > extent - 1 - margin ? extent - 1 - margin : v;
    }

    /// The whole surface is the picture's width; up and down goes half as far again, because the
    /// picture is much wider than high. Leaves room at the sides for the end of a swipe.
    void place(const TouchpadGesture& g, int width, int height) {
        to_x_ = within(width / 2 + g.dx * width / 4096, width, width / 50 + width / 12);
        to_y_ = within(height / 2 - g.dy * height * 3 / (4096 * 2), height, height / 50);
    }

    bool dragging_;
    bool zooming_;
    bool ending_;    // the finger is gone; the one on the picture goes its last way
    bool blocked_;
    bool cut_;       // the zoom reported now was interrupted
    bool knob_used_;
    int half_;       // of the way between the two fingers
    int zoom_base_;  // that at 100 percent
    int zoom_from_;  // percent when the zoom began, while its way is not clear; 0: none
    uint32_t knob_ms_;
    uint32_t last_ms_;
    uint32_t start_ms_;
    uint32_t from_ms_;
    uint32_t way_ms_;  // 0: there
    int x_;            // on the picture now
    int y_;
    int from_x_;
    int from_y_;
    int from_half_;
    int to_x_;
    int to_y_;
    int to_half_;
    int least_dx_;  // of this gesture
    int most_dx_;
};

}  // namespace platform
}  // namespace carplay

#endif  // CARPLAY_PLATFORM_TOUCHPAD_HPP
