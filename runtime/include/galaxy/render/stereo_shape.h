#pragma once

// Stereoscopic 3D, the parts that do not depend on a renderer: the output modes, the settings and their limits, which
// eye a pixel of the output shows and where it reads its picture, the eye's shift of a point at a depth, and the
// anaglyph mix. The options are those of Conker's Bad Fur Day recompilation (separation, convergence, auto convergence,
// comfort target, HUD depth, 3D gamma, ghost reduction). A renderer draws the two eyes (stereo_eye_shift_ndc gives each
// one's horizontal shift of the view) and composes them with stereo_pick; the tests (stereo_shape_tests.cpp) hold the
// arithmetic.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace galaxy::render::stereo {

enum class Mode : std::uint8_t {
    Off,
    SideBySide,      // half-width eyes, left eye on the left
    SideBySideFull,  // full-width eyes: the output is twice as wide as the window's picture
    TopAndBottom,    // half-height eyes, left eye on top
    CrossEyed,       // side by side with the eyes swapped
    RowInterleaved,  // left eye on even rows
    ColumnInterleaved,  // left eye on even columns
    Checkerboard,    // left eye where x + y is even
    Anaglyph,        // red (left) and cyan (right)
    Count
};

struct Settings {
    Mode mode = Mode::Off;
    float separation = 0.5f;     // 0 to 1: the eyes' distance, a share of the most the eyes may be apart
    float convergence = 0.5f;    // 0 to 1: the depth that shows at the screen (convergence_distance)
    bool auto_convergence = false;
    float comfort_target = 0.5f; // 0 to 1: how far the nearest thing in a view may stand in front of the screen
    float auto_distance = 0.0f;  // the renderer's measure for auto convergence (game units; 0 none yet)
    float hud_depth = 0.0f;      // -1 to 1: the HUD's disparity, as a share of the separation (+ in front)
    float gamma = 1.0f;          // 1 to 2: the 3D gamma lift of the output, in^(1/gamma), as Conker's
    float ghost_contrast = 1.0f; // 0.5 to 1: the output's range squeezed toward mid-grey (1 off), as Conker's
    float black_floor = 0.0f;    // 0 to 0.2: the output's black lifted by this much (0 off)
    bool swap_eyes = false;
};

// A whole eye's shift of the view at the maximum separation, as a share of the picture's width (NDC is 2 wide).
inline constexpr float kMaxSeparationNdc = 0.06f;

[[nodiscard]] inline float clamp01(float v) noexcept {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

// The settings as the renderer may use them: every value in its range, a bad value (NaN) at its default's side.
[[nodiscard]] inline Settings sanitize(Settings s) noexcept {
    if (static_cast<unsigned>(s.mode) >= static_cast<unsigned>(Mode::Count)) {
        s.mode = Mode::Off;
    }
    s.separation = clamp01(s.separation);
    s.convergence = clamp01(s.convergence);
    s.comfort_target = clamp01(s.comfort_target);
    s.ghost_contrast = std::isfinite(s.ghost_contrast) ? std::clamp(s.ghost_contrast, 0.5f, 1.0f) : 1.0f;
    s.black_floor = std::isfinite(s.black_floor) ? std::clamp(s.black_floor, 0.0f, 0.2f) : 0.0f;
    s.auto_distance = std::isfinite(s.auto_distance) ? std::max(s.auto_distance, 0.0f) : 0.0f;
    s.hud_depth = std::isfinite(s.hud_depth) ? std::clamp(s.hud_depth, -1.0f, 1.0f) : 0.0f;
    s.gamma = std::isfinite(s.gamma) ? std::clamp(s.gamma, 1.0f, 2.0f) : 1.0f;
    return s;
}

[[nodiscard]] inline bool active(const Settings& s) noexcept { return s.mode != Mode::Off; }

// Only the modes that carry one picture per eye in a window's width or height: the picture a renderer draws for each eye
// is the whole window's size, except where the output holds both side by side in full.
[[nodiscard]] inline std::uint32_t output_width(Mode mode, std::uint32_t window_width) noexcept {
    return mode == Mode::SideBySideFull ? window_width * 2u : window_width;
}

// The horizontal shift of eye `eye` (0 left, 1 right) of a point at `depth01` (0 at the near plane, 1 at the far), in
// NDC: zero at the convergence depth, the left eye's view moves right for points nearer than it (crossed disparity).
// `convergence01` is the screen's depth.
[[nodiscard]] inline float eye_shift_ndc(const Settings& s, int eye, float depth01) noexcept {
    const float sign = (eye == 0) != s.swap_eyes ? 1.0f : -1.0f;
    const float half = 0.5f * s.separation * kMaxSeparationNdc;
    // Disparity is proportional to 1/depth's distance from the screen: a plain linear model in depth01 keeps the
    // arithmetic bounded at the far plane, which is all the comfort limit needs.
    const float d = (clamp01(s.convergence) - clamp01(depth01));
    return sign * half * d * 2.0f;
}

// The HUD's shift for an eye: its disparity, the share of the maximum separation it asks for.
[[nodiscard]] inline float hud_shift_ndc(const Settings& s, int eye) noexcept {
    const float sign = (eye == 0) != s.swap_eyes ? 1.0f : -1.0f;
    return sign * 0.5f * s.hud_depth * s.separation * kMaxSeparationNdc;
}


// The depth, in the game's units, that shows at the screen's plane for a convergence setting, and the eye's half distance
// at the full separation. A view's own near and far planes are too far apart to scale by.
inline constexpr float kNearestConvergence = 200.0f;
inline constexpr float kFarthestConvergence = 4000.0f;
inline constexpr float kMaxEyeOffset = 40.0f;

[[nodiscard]] inline float convergence_distance(const Settings& s) noexcept {
    const float chosen = kNearestConvergence + clamp01(s.convergence) * (kFarthestConvergence - kNearestConvergence);
    // Auto convergence may bring the plane in, but not inside the supported range or past the convergence the player chose.
    return s.auto_convergence && s.auto_distance > 0.0f
               ? std::min(chosen, std::clamp(s.auto_distance, kNearestConvergence, kFarthestConvergence))
               : chosen;
}

// The shift in NDC of the nearest thing in front of the screen that auto convergence allows: the comfort target's share of
// this, for one eye.
inline constexpr float kMaxPopOutNdc = 0.03f;

// The convergence distance that keeps a thing `nearest_w` away (in the view's w) within the comfort target's pop out for
// this separation, for a projection of x scale `p00`: its shift 1/w - 1/D times p00 times the eye's offset is
// comfort * kMaxPopOutNdc, solved for D. The result stays in the supported convergence range; 0 where nothing is known or
// the eyes do not move.
[[nodiscard]] inline float auto_distance_for(const Settings& s, float p00, float nearest_w) noexcept {
    const float half = 0.5f * s.separation * 2.0f * kMaxEyeOffset * 0.5f;
    if (!(nearest_w > 1.0f) || !(p00 > 0.0f) || !(half > 0.0f) || !std::isfinite(nearest_w)) {
        return 0.0f;
    }
    const float allowed = clamp01(s.comfort_target) * kMaxPopOutNdc / (p00 * half);  // 1/w - 1/D at most
    const float inverse = 1.0f / nearest_w - allowed;
    const float distance = inverse > 1.0f / kFarthestConvergence ? 1.0f / inverse : kFarthestConvergence;
    return std::clamp(distance, kNearestConvergence, kFarthestConvergence);
}

// Move toward a nearer bound promptly without abrupt whole-scene disparity shifts; move the plane back out slowly.
[[nodiscard]] inline float ease_auto_distance(float held, float target) noexcept {
    if (!(target > 0.0f) || !std::isfinite(target)) {
        return held;
    }
    if (!(held > 0.0f) || !std::isfinite(held)) {
        return target;
    }
    const float rate = target < held ? 0.1f : 0.01f;
    return held + (target - held) * rate;
}

// What an eye changes in a perspective view's projection: its eye space moves by `translate_x` along x before the
// projection (parallax, 1/w), and the picture then shifts by `screen_shift` * w in clip x (the same form as a temporal
// jitter), which takes the parallax of a point at the convergence distance back to zero. `p00` is the projection's
// x scale (matrix[0][0]).
struct EyeView {
    float translate_x = 0.0f;
    float screen_shift = 0.0f;
};

[[nodiscard]] inline EyeView eye_view(const Settings& s, int eye, float p00) noexcept {
    // The left eye sees the scene shifted right: its camera is to the left.
    const float sign = (eye == 0) != s.swap_eyes ? 1.0f : -1.0f;
    EyeView v;
    v.translate_x = sign * 0.5f * s.separation * 2.0f * kMaxEyeOffset * 0.5f;
    const float distance = convergence_distance(s);
    v.screen_shift = distance > 0.0f ? -p00 * v.translate_x / distance : 0.0f;
    return v;
}

struct Pick {
    int eye = 0;      // 0 left, 1 right (before swap_eyes)
    float u = 0.0f;   // where the eye's picture is read, 0 to 1
    float v = 0.0f;
    bool both = false;  // an anaglyph reads both eyes at (u, v)
};

// Which eye the output pixel (x, y) of a window `width` by `height` shows and where it reads: the pixel's centre in the
// eye's picture. For SideBySideFull `width` is the output's, twice the picture's.
[[nodiscard]] inline Pick pick(Mode mode, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
                               bool swap_eyes) noexcept {
    Pick p;
    const float w = static_cast<float>(std::max(width, 1u));
    const float h = static_cast<float>(std::max(height, 1u));
    const float px = (static_cast<float>(x) + 0.5f) / w;
    const float py = (static_cast<float>(y) + 0.5f) / h;
    p.u = px;
    p.v = py;
    switch (mode) {
        case Mode::Off:
            break;
        case Mode::SideBySide:
        case Mode::SideBySideFull:
        case Mode::CrossEyed: {
            const bool right_half = px >= 0.5f;
            p.eye = right_half ? 1 : 0;
            p.u = right_half ? (px - 0.5f) * 2.0f : px * 2.0f;
            if (mode == Mode::CrossEyed) {
                p.eye ^= 1;
            }
            break;
        }
        case Mode::TopAndBottom: {
            const bool bottom = py >= 0.5f;
            p.eye = bottom ? 1 : 0;
            p.v = bottom ? (py - 0.5f) * 2.0f : py * 2.0f;
            break;
        }
        case Mode::RowInterleaved:
            p.eye = static_cast<int>(y & 1u);
            break;
        case Mode::ColumnInterleaved:
            p.eye = static_cast<int>(x & 1u);
            break;
        case Mode::Checkerboard:
            p.eye = static_cast<int>((x + y) & 1u);
            break;
        case Mode::Anaglyph:
            p.both = true;
            break;
        case Mode::Count:
            break;
    }
    if (swap_eyes && !p.both) {
        p.eye ^= 1;
    }
    return p;
}

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f;
};

// Red-cyan: the left eye's red, the right eye's green and blue.
[[nodiscard]] inline Rgb anaglyph(Rgb left, Rgb right) noexcept { return {left.r, right.g, right.b}; }

// What the output of every mode goes through last (Conker's): the gamma lift, the squeeze toward mid-grey, the lifted black.
[[nodiscard]] inline Rgb finish(Rgb c, const Settings& s) noexcept {
    const auto channel = [&s](float v) {
        v = std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / std::clamp(s.gamma, 1.0f, 2.0f));
        v = (v - 0.5f) * std::clamp(s.ghost_contrast, 0.5f, 1.0f) + 0.5f;
        const float floor = std::clamp(s.black_floor, 0.0f, 0.2f);
        return v * (1.0f - floor) + floor;
    };
    return {channel(c.r), channel(c.g), channel(c.b)};
}

}  // namespace galaxy::render::stereo
