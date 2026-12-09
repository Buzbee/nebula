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
    float separation = 0.5f;     // 0 to 1: the eyes' distance, a share of kMaxSeparationNdc
    float convergence = 0.5f;    // 0 to 1: the depth that shows at the screen, between the near and far planes
    bool auto_convergence = false;
    float comfort_target = 0.5f; // 0 to 1: the nearest depth auto convergence keeps behind the screen's plane
    float hud_depth = 0.0f;      // -1 to 1: the HUD's disparity, as a share of the separation (+ in front)
    float gamma = 1.0f;          // 0.5 to 2.5: applied to the picture of each eye before an anaglyph or a lens mix
    float ghost_reduction = 0.0f;// 0 to 1: how much of the other eye's channel an anaglyph removes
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
    s.ghost_reduction = clamp01(s.ghost_reduction);
    s.hud_depth = std::isfinite(s.hud_depth) ? std::clamp(s.hud_depth, -1.0f, 1.0f) : 0.0f;
    s.gamma = std::isfinite(s.gamma) ? std::clamp(s.gamma, 0.5f, 2.5f) : 1.0f;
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

// The convergence that keeps the nearest depth `nearest01` at the comfort target's disparity: the nearest point sits
// `comfort_target` of the separation in front of the screen, the rest behind it.
[[nodiscard]] inline float auto_convergence_for(const Settings& s, float nearest01) noexcept {
    return clamp01(clamp01(nearest01) + s.comfort_target * 0.5f);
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
    return kNearestConvergence + clamp01(s.convergence) * (kFarthestConvergence - kNearestConvergence);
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

// An eye's colour after the 3D gamma (the picture is taken to a power before the mix, as Conker's does, and back).
[[nodiscard]] inline Rgb apply_gamma(Rgb c, float gamma) noexcept {
    const float g = std::clamp(gamma, 0.5f, 2.5f);
    return {std::pow(std::max(c.r, 0.0f), g), std::pow(std::max(c.g, 0.0f), g), std::pow(std::max(c.b, 0.0f), g)};
}

// Red-cyan: the left eye's red, the right eye's green and blue. Ghost reduction takes `ghost_reduction` of what each eye
// shows in the other's channel away from it (the right eye's red leaks into the left's filter, and the reverse),
// clamped at zero. `swap_eyes` has been applied by the caller.
[[nodiscard]] inline Rgb anaglyph(Rgb left, Rgb right, float ghost_reduction, float gamma) noexcept {
    const float k = clamp01(ghost_reduction);
    left = apply_gamma(left, gamma);
    right = apply_gamma(right, gamma);
    // The part of the right eye's red the left's red filter lets through, and the left eye's cyan in the right.
    const float red = std::max(left.r - k * right.r * 0.5f, 0.0f);
    const float green = std::max(right.g - k * left.g * 0.5f, 0.0f);
    const float blue = std::max(right.b - k * left.b * 0.5f, 0.0f);
    const float inv = 1.0f / std::clamp(gamma, 0.5f, 2.5f);
    return {std::pow(red, inv), std::pow(green, inv), std::pow(blue, inv)};
}

}  // namespace galaxy::render::stereo
