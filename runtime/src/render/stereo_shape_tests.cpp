// SPDX-License-Identifier: GPL-3.0-only
// The stereo core (stereo_shape.h): the settings' limits, each mode's eye and read place for every pixel of a small
// window (each pixel one eye, the halves whole, the interleaves alternating), the eye shift's zero at the convergence
// and its opposite signs, the anaglyph's channels and ghost reduction, auto convergence's comfort target.
#include "galaxy/render/stereo_shape.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace st = galaxy::render::stereo;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}
bool near(float a, float b, float e = 1e-5f) { return std::fabs(a - b) <= e; }
}  // namespace

int main() {
    // Limits.
    st::Settings s;
    s.separation = 7.0f;
    s.convergence = -3.0f;
    s.gamma = std::numeric_limits<float>::quiet_NaN();
    s.hud_depth = -9.0f;
    s.mode = static_cast<st::Mode>(200);
    s = st::sanitize(s);
    check(s.separation == 1.0f && s.convergence == 0.0f, "01 ranges clamp");
    check(s.gamma == 1.0f && s.hud_depth == -1.0f && s.mode == st::Mode::Off, "nan gamma, hud, bad mode");

    // Shift: zero at convergence, opposite for the eyes, none at zero separation.
    st::Settings t;
    t.separation = 1.0f;
    t.convergence = 0.4f;
    check(near(st::eye_shift_ndc(t, 0, 0.4f), 0.0f) && near(st::eye_shift_ndc(t, 1, 0.4f), 0.0f), "zero at screen");
    check(near(st::eye_shift_ndc(t, 0, 0.1f), -st::eye_shift_ndc(t, 1, 0.1f)), "eyes opposite");
    check(st::eye_shift_ndc(t, 0, 0.1f) > 0.0f && st::eye_shift_ndc(t, 0, 0.9f) < 0.0f, "near and far signs");
    t.separation = 0.0f;
    check(st::eye_shift_ndc(t, 0, 0.0f) == 0.0f, "no separation, no shift");
    t.separation = 1.0f;
    t.swap_eyes = true;
    check(st::eye_shift_ndc(t, 0, 0.1f) < 0.0f, "swap flips");
    check(std::fabs(st::eye_shift_ndc(t, 0, 0.0f)) <= st::kMaxSeparationNdc, "bounded by the maximum");

    // Auto convergence: with it off the chosen distance stands; on, it only comes in, and the nearest thing's shift stays
    // within the comfort target's.
    st::Settings a;
    a.separation = 1.0f;
    a.convergence = 1.0f;
    const float chosen = st::convergence_distance(a);
    a.auto_convergence = true;
    a.auto_distance = 100000.0f;
    check(st::convergence_distance(a) == chosen, "auto never goes past the chosen distance");
    a.comfort_target = 0.5f;
    const float d = st::auto_distance_for(a, 1.2f, 300.0f);
    check(d > 0.0f && d < chosen, "a near thing brings the plane in");
    check(st::auto_distance_for(a, 1.2f, 5.0f) == st::kNearestConvergence,
          "an extremely near bound cannot pull the plane inside its supported range");
    a.auto_distance = 5.0f;
    check(st::convergence_distance(a) == st::kNearestConvergence, "the applied auto plane stays in its supported range");
    a.auto_distance = d;
    const st::EyeView ev = st::eye_view(a, 0, 1.2f);
    const float pop = 1.2f * ev.translate_x / 300.0f + ev.screen_shift;
    check(near(pop, a.comfort_target * st::kMaxPopOutNdc, 1e-4f), "the nearest thing sits at the comfort target");
    check(st::auto_distance_for(a, 1.2f, 0.0f) == 0.0f && st::auto_distance_for(a, 1.2f, 1e9f) > 0.0f, "unknown and far");
    a.comfort_target = 0.0f;
    const float zero = st::auto_distance_for(a, 1.2f, 300.0f);
    check(near(zero, 300.0f, 0.5f), "comfort 0 puts the plane on the nearest thing");

    const float inward = st::ease_auto_distance(1000.0f, 900.0f);
    const float outward = st::ease_auto_distance(1000.0f, 1100.0f);
    check(inward < 1000.0f && outward > 1000.0f, "small target changes keep convergence moving");
    check(1000.0f - inward > outward - 1000.0f, "convergence moves inward faster than outward");
    check(near(inward, 997.0f), "nearer target gets a gradual convergence correction");
    check(st::ease_auto_distance(1000.0f, 500.0f) > 500.0f &&
              st::ease_auto_distance(1000.0f, 1500.0f) < 1500.0f,
          "large target changes are eased, not snapped");
    check(st::ease_auto_distance(0.0f, 500.0f) == 500.0f && st::ease_auto_distance(1000.0f, 0.0f) == 1000.0f,
          "first and missing measurements");

    // Modes: every pixel has one eye (an anaglyph both); layout facts.
    const std::uint32_t W = 8, H = 4;
    int left_halves = 0, left_rows = 0, left_cols = 0, left_checks = 0;
    for (std::uint32_t y = 0; y < H; ++y) {
        for (std::uint32_t x = 0; x < W; ++x) {
            const auto sbs = st::pick(st::Mode::SideBySide, x, y, W, H, false);
            check(sbs.eye == (x >= W / 2 ? 1 : 0), "sbs eye");
            check(sbs.u >= 0.0f && sbs.u <= 1.0f, "sbs u");
            left_halves += sbs.eye == 0;
            const auto cross = st::pick(st::Mode::CrossEyed, x, y, W, H, false);
            check(cross.eye != sbs.eye && near(cross.u, sbs.u), "cross eyed swaps");
            const auto tab = st::pick(st::Mode::TopAndBottom, x, y, W, H, false);
            check(tab.eye == (y >= H / 2 ? 1 : 0) && near(tab.u, (x + 0.5f) / W), "tab");
            left_rows += st::pick(st::Mode::RowInterleaved, x, y, W, H, false).eye == 0;
            left_cols += st::pick(st::Mode::ColumnInterleaved, x, y, W, H, false).eye == 0;
            left_checks += st::pick(st::Mode::Checkerboard, x, y, W, H, false).eye == 0;
            check(st::pick(st::Mode::Anaglyph, x, y, W, H, true).both, "anaglyph both");
            check(st::pick(st::Mode::SideBySide, x, y, W, H, true).eye != sbs.eye, "swap");
        }
    }
    check(left_halves == 16 && left_rows == 16 && left_cols == 16 && left_checks == 16, "half the pixels per eye");
    check(st::output_width(st::Mode::SideBySideFull, 1920) == 3840 && st::output_width(st::Mode::SideBySide, 1920) == 1920,
          "full side by side doubles");
    // Side by side reads each eye's whole picture once across its half.
    check(near(st::pick(st::Mode::SideBySide, 0, 0, 8, 4, false).u, 0.125f) &&
          near(st::pick(st::Mode::SideBySide, 7, 0, 8, 4, false).u, 0.875f), "sbs span");

    // Anaglyph and the output's finish.
    const st::Rgb L{1.0f, 0.5f, 0.25f}, R{0.2f, 0.8f, 0.6f};
    const auto an = st::anaglyph(L, R);
    check(near(an.r, 1.0f) && near(an.g, 0.8f) && near(an.b, 0.6f), "red left, cyan right");
    st::Settings f;
    const auto same = st::finish(L, f);
    check(near(same.r, L.r) && near(same.g, L.g) && near(same.b, L.b), "defaults change nothing");
    f.gamma = 2.0f;
    check(near(st::finish({0.25f, 0.0f, 1.0f}, f).r, 0.5f) && st::finish({0.0f, 0.0f, 1.0f}, f).b == 1.0f, "gamma lifts the middle");
    f.gamma = 1.0f;
    f.ghost_contrast = 0.5f;
    check(near(st::finish({1.0f, 0.0f, 0.5f}, f).r, 0.75f) && near(st::finish({1.0f, 0.0f, 0.5f}, f).g, 0.25f), "contrast squeezes");
    f.ghost_contrast = 1.0f;
    f.black_floor = 0.1f;
    check(near(st::finish({0.0f, 1.0f, 0.5f}, f).r, 0.1f) && near(st::finish({0.0f, 1.0f, 0.5f}, f).g, 1.0f), "black floor lifts black");

    // HUD.
    st::Settings h;
    h.separation = 1.0f;
    h.hud_depth = 1.0f;
    check(near(st::hud_shift_ndc(h, 0), -st::hud_shift_ndc(h, 1)) && st::hud_shift_ndc(h, 0) != 0.0f, "hud shift");

    // Eye view: a point at the convergence distance does not move between the eyes; nearer ones cross.
    st::Settings e;
    e.separation = 1.0f;
    e.convergence = 0.5f;
    const float p00 = 1.2f;
    const float D = st::convergence_distance(e);
    for (int eye = 0; eye < 2; ++eye) {
        const auto v = st::eye_view(e, eye, p00);
        const float at = [&](float w) { return p00 * v.translate_x / w + v.screen_shift; }(D);
        check(near(at, 0.0f, 1e-6f), "convergence point stays put");
    }
    const auto l = st::eye_view(e, 0, p00), r = st::eye_view(e, 1, p00);
    check(near(l.translate_x, -r.translate_x) && l.translate_x > 0.0f, "left camera is left");
    check(p00 * l.translate_x / (D * 0.5f) + l.screen_shift > 0.0f, "near point shifts right in the left eye");
    e.separation = 0.0f;
    check(st::eye_view(e, 0, p00).translate_x == 0.0f && st::eye_view(e, 0, p00).screen_shift == 0.0f, "no separation");

    if (failures == 0) {
        std::printf("stereo_shape_tests: ok\n");
    }
    return failures == 0 ? 0 : 1;
}
