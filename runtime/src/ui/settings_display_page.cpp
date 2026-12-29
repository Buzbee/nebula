// SPDX-FileCopyrightText: 2026 keepvaibin
// SPDX-License-Identifier: GPL-3.0-only
#include "galaxy/ui/settings_display_page.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <string>
#include <utility>

namespace galaxy::ui {
using namespace galaxy::render;
bool hdr_offered(const render::RenderFeatureStatus& renderer_hdr, bool display_hdr, bool display_switchable) noexcept {
    return renderer_hdr.implemented && renderer_hdr.runtime_supported && (display_hdr || display_switchable);
}

std::vector<SettingsRow> display_page(const RenderConfig& render, const DisplayPageHost& host) {
    std::vector<SettingsRow> rows;
    char text[96]{};
    const DisplayPageState state = host.query(render);
    rows.push_back({"SCREEN", {}, nullptr, {}, true});
    if (!state.fullscreen_only) {
        std::string value = "PRIMARY";
        if (state.current_monitor && *state.current_monitor < state.monitors.size()) {
            const std::size_t index = *state.current_monitor;
            const auto& monitor = state.monitors[index];
            const std::string name = monitor.name.empty() ? std::string("Display") : mods_ui_text(monitor.name, 22u);
            std::snprintf(text, sizeof(text), "%u %s", static_cast<unsigned>(index + 1u), name.c_str());
            value = text;
        }
        SettingsRow row{"MONITOR", value, nullptr, "THE DISPLAY THE GAME RUNS ON"};
        if (state.monitors.size() >= 2u) {
            row.change = [&host](RenderConfig& draft, int delta) {
                const auto live = host.query(draft);
                if (live.monitors.empty()) return;
                const std::size_t index = std::min(live.current_monitor.value_or(0u), live.monitors.size() - 1u);
                const std::size_t next = settings_step(static_cast<unsigned>(index), static_cast<unsigned>(live.monitors.size()), delta);
                if (next == index) return;
                const std::string& device = live.monitors[next].id;
                draft.monitor.fill('\0');
                std::memcpy(draft.monitor.data(), device.data(), std::min(device.size(), draft.monitor.size() - 1u));
                host.changed(DisplayChange::Monitor, draft);
            };
        }
        rows.push_back(std::move(row));
    }
    if (!state.fullscreen_only) {
        static constexpr const char* kModes[] = {"WINDOWED", "BORDERLESS FULLSCREEN"};
        rows.push_back({"DISPLAY MODE", kModes[std::min(render.display_mode, kDisplayBorderless)],
                        [&host](RenderConfig& draft, int delta) {
                            draft.display_mode = settings_step(std::min(draft.display_mode, kDisplayBorderless), 2u, delta);
                            host.changed(DisplayChange::Mode, draft);
                        },
                        "BORDERLESS FILLS THE SCREEN AND SWITCHES INSTANTLY"});
    }
    if (!state.fullscreen_only) {
        const auto [w, h] = state.output_size;
        std::snprintf(text, sizeof(text), "%uX%u", w, h);
        SettingsRow row{"RESOLUTION", text, nullptr, "BORDERLESS USES THE DESKTOP RESOLUTION"};
        if (render.display_mode == kDisplayWindowed) {
            row.help = "THE WINDOW SIZE";
            row.change = [&host](RenderConfig& draft, int delta) {
                const auto sizes = host.query(draft).window_sizes;  // smallest first
                if (sizes.empty()) return;
                std::size_t index = 0u;
                for (std::size_t i = 0; i < sizes.size(); ++i) {
                    if (std::uint64_t{sizes[i].first} * sizes[i].second <=
                        std::uint64_t{draft.window_width} * draft.window_height) {
                        index = i;
                    }
                }
                const int moved = static_cast<int>(index) + delta;
                if (moved < 0 || moved >= static_cast<int>(sizes.size())) return;
                draft.window_width = sizes[static_cast<std::size_t>(moved)].first;
                draft.window_height = sizes[static_cast<std::size_t>(moved)].second;
                host.changed(DisplayChange::Resolution, draft);
            };
        }
        rows.push_back(std::move(row));
    }
    {
        const unsigned hz = state.frame_rates.refresh_hz;
        // A rate the system did not report is said so, not guessed.
        if (hz != 0u) {
            std::snprintf(text, sizeof(text), "%u HZ", hz);
        } else {
            std::snprintf(text, sizeof(text), "UNKNOWN");
        }
        std::string value = text;
        const char* help = state.fullscreen_only ? "FOLLOWS THE PHONE DISPLAY" : "SET IN THE SYSTEM DISPLAY SETTINGS";
        // A display whose refreshes follow the pictures (G2.3.5): its mode's rate is the fastest, and each picture is
        // shown as it comes.
        if (state.frame_rates.variable_refresh) {
            value += " (VARIABLE)";
            help = "THE DISPLAY REFRESHES WHEN EACH FRAME IS READY";
        }
        rows.push_back({"REFRESH RATE", value, nullptr, help});
    }
    {
        static constexpr const char* kAspects[] = {"AUTO", "4:3", "3:2", "16:10", "16:9", "21:9", "32:9", "48:9"};
        static_assert(std::size(kAspects) == kAspectModeCount);
        rows.push_back({"ASPECT RATIO", kAspects[std::min(render.aspect_mode, kAspectModeCount - 1u)],
                        [&host](RenderConfig& draft, int delta) {
                            draft.aspect_mode = settings_step(draft.aspect_mode, kAspectModeCount, delta);
                            host.changed(DisplayChange::Aspect, draft);
                        },
                        "AUTO MATCHES THE WINDOW. WIDER SHOWS MORE OF THE WORLD"});
    }
    if (kStereoBackend) {
        // Stereoscopic 3D: the scene drawn twice, once for each eye (stereo_shape.h).
        static constexpr const char* kModes[] = {"OFF", "SIDE BY SIDE", "SIDE BY SIDE FULL", "TOP AND BOTTOM", "CROSS-EYED", "ROW INTERLACED", "COLUMN INTERLACED", "CHECKERBOARD", "ANAGLYPH"};
        static constexpr unsigned kModeValues[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};  // stereo::Mode
        static_assert(std::size(kModes) == std::size(kModeValues));
        unsigned shown = 0u;
        for (unsigned i = 0; i < std::size(kModeValues); ++i) {
            if (kModeValues[i] == render.stereo_mode) shown = i;
        }
        rows.push_back({"3D MODE", kModes[shown],
                        [](RenderConfig& draft, int delta) {
                            unsigned at = 0u;
                            for (unsigned i = 0; i < std::size(kModeValues); ++i) {
                                if (kModeValues[i] == draft.stereo_mode) at = i;
                            }
                            draft.stereo_mode = kModeValues[settings_step(at, static_cast<unsigned>(std::size(kModeValues)), delta)];
                        },
                        "DRAWS THE SCENE FOR EACH EYE. FULL SIDE BY SIDE GIVES EACH EYE ITS OWN HALF OF THE WINDOW AT THE NORMAL SHAPE, FOR AR GLASSES. TURNS OFF IN-BETWEEN PICTURES, UPSCALING AND FRAME GENERATION"});
        if (render.stereo_mode != 0u) {
            std::snprintf(text, sizeof(text), "%u%%", render.stereo_separation);
            rows.push_back({"3D SEPARATION", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_separation = static_cast<unsigned>(std::clamp(static_cast<int>(draft.stereo_separation) + delta * 5, 0, 100));
                            },
                            "DISTANCE BETWEEN THE EYES. LOWER IS MORE COMFORTABLE"});
            std::snprintf(text, sizeof(text), "%u%%", render.stereo_convergence);
            rows.push_back({"3D CONVERGENCE", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_convergence = static_cast<unsigned>(std::clamp(static_cast<int>(draft.stereo_convergence) + delta * 5, 0, 100));
                            },
                            "THE DISTANCE THAT SITS AT THE SCREEN. NEARER THINGS POP OUT"});
            std::snprintf(text, sizeof(text), "%d%%", render.stereo_hud_depth);
            rows.push_back({"3D HUD DEPTH", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_hud_depth = std::clamp(draft.stereo_hud_depth + delta * 5, -100, 100);
                            },
                            "HOW FAR IN FRONT OF THE SCREEN THE HUD SITS"});
            rows.push_back({"3D AUTO CONVERGENCE", render.stereo_auto_convergence ? "ON" : "OFF",
                            [](RenderConfig& draft, int) { draft.stereo_auto_convergence = !draft.stereo_auto_convergence; },
                            "PULLS THE SCREEN'S PLANE IN SO CLOSE THINGS DO NOT POP OUT TOO FAR. NEVER PAST 3D CONVERGENCE"});
            if (render.stereo_auto_convergence) {
                std::snprintf(text, sizeof(text), "%u%%", render.stereo_comfort);
                rows.push_back({"3D COMFORT TARGET", text,
                                [](RenderConfig& draft, int delta) {
                                    draft.stereo_comfort = static_cast<unsigned>(
                                        std::clamp(static_cast<int>(draft.stereo_comfort) + delta * 5, 0, 100));
                                },
                                "HOW FAR THE NEAREST THING MAY STAND IN FRONT OF THE SCREEN. 0 PUTS THE PLANE ON IT"});
            }
            std::snprintf(text, sizeof(text), "%u.%02u", render.stereo_gamma / 100u, render.stereo_gamma % 100u);
            rows.push_back({"3D GAMMA", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_gamma = static_cast<unsigned>(std::clamp(static_cast<int>(draft.stereo_gamma) + delta * 5, 100, 200));
                            },
                            "BRIGHTENS THE PICTURE FOR THE LIGHT 3D GLASSES TAKE AWAY. 1.20 TO 1.30 SUITS MOST PASSIVE DISPLAYS"});
            std::snprintf(text, sizeof(text), "%u%%", render.stereo_contrast);
            rows.push_back({"3D GHOST CONTRAST", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_contrast = static_cast<unsigned>(std::clamp(static_cast<int>(draft.stereo_contrast) + delta * 5, 50, 100));
                            },
                            "SQUEEZES THE PICTURE'S RANGE TO HIDE THE FAINT COPY OF THE OTHER EYE. 100% IS OFF; TRY 90%"});
            std::snprintf(text, sizeof(text), "%u%%", render.stereo_black_floor);
            rows.push_back({"3D BLACK FLOOR", text,
                            [](RenderConfig& draft, int delta) {
                                draft.stereo_black_floor = static_cast<unsigned>(std::clamp(static_cast<int>(draft.stereo_black_floor) + delta, 0, 20));
                            },
                            "LIFTS BLACK FOR DISPLAYS THAT CANCEL CROSSTALK BY SUBTRACTING THE OTHER EYE. 0% IS OFF"});
            rows.push_back({"3D SWAP EYES", render.stereo_swap_eyes ? "ON" : "OFF",
                            [](RenderConfig& draft, int) { draft.stereo_swap_eyes = !draft.stereo_swap_eyes; },
                            "FOR A DISPLAY OR VIEWER THAT SHOWS THE EYES THE OTHER WAY ROUND"});
        }
    }
    if (state.frame_rates.vsync_fixed) {
        rows.push_back({"VSYNC", "ON", nullptr, "THIS DISPLAY ALWAYS WAITS FOR ITS REFRESH"});
    } else {
        // In the order of how long a picture waits.
        const auto modes = [](const DisplayPageState& now) {
            std::vector<PresentMode> offered{PresentMode::Half, PresentMode::Vsync};
            if (now.fast_offered) offered.push_back(PresentMode::Fast);
            offered.push_back(PresentMode::Immediate);
            return offered;
        };
        const PresentMode mode = render.chosen.present_mode;
        const char* value = mode == PresentMode::Half        ? "HALF THE REFRESH RATE"
                            : mode == PresentMode::Immediate ? "OFF"
                            : mode == PresentMode::Fast      ? state.fast_offered ? "FAST" : "FAST (NOT ON THIS DISPLAY)"
                                                             : "ON";
        rows.push_back({"VSYNC", value,
                        [&host, modes](RenderConfig& draft, int delta) {
                            const std::vector<PresentMode> offered = modes(host.query(draft));
                            const auto at = std::find(offered.begin(), offered.end(), draft.chosen.present_mode);
                            // One this display does not offer steps from ON, which is what runs.
                            const std::size_t index = at != offered.end() ? static_cast<std::size_t>(at - offered.begin()) : 1u;
                            draft.chosen.present_mode =
                                offered[settings_step(static_cast<unsigned>(index), static_cast<unsigned>(offered.size()), delta)];
                            derive_engine_fields(draft, auto_upscaler());
                            normalize_interpolation(draft, host.query(draft).frame_rates);
                        },
                        mode == PresentMode::Fast ? "SHOWS THE NEWEST FRAME AT EACH REFRESH. NO TEARING, AND THE GAME NEVER WAITS"
                                                  : "WAITS FOR THE DISPLAY: NO TEARING, A LITTLE MORE LATENCY"});
    }
    // Only on a display that takes HDR: the picture is sent as HDR10, white at the paper white, highlights up to the
    // display's peak. Windows HDR off for it: the game turns it on while HDR is on, and off again (render/os_hdr.h).
    if (state.hdr_offered) {
        // HDR applied and the picture not HDR yet: why.
        const char* waiting = state.hdr_refused ? "WINDOWS HDR IS OFF FOR THIS DISPLAY" : "WAITING FOR THE DISPLAY TO SWITCH TO HDR";
        const bool waits = state.hdr_in_use && !state.hdr_active;
        rows.push_back({"HDR", render.hdr ? "ON" : "OFF",
                        [](RenderConfig& draft, int) { draft.hdr = !draft.hdr; },
                        render.hdr && waits         ? waiting
                        : !state.hdr_display_on ? "TURNS ON WINDOWS HDR WHILE THE GAME RUNS"
                                                : "WIDE BRIGHTNESS RANGE ON AN HDR DISPLAY"});
        if (render.hdr) {
            std::snprintf(text, sizeof(text), "%u NITS", std::clamp(render.paper_white, 80u, 500u));
            rows.push_back({"PAPER WHITE", text,
                            [](RenderConfig& draft, int delta) {
                                draft.paper_white = static_cast<unsigned>(std::clamp(static_cast<int>(draft.paper_white) + delta * 10, 80, 500));
                            },
                            "THE BRIGHTNESS OF WHITE. RAISE IT IN A BRIGHT ROOM"});
            // The display's own peak and black found on test patterns, and the paper white over the game: only on an
            // HDR picture (HDR applied and the swap chain HDR10, frame generation or not).
            const bool ready = state.hdr_in_use && state.hdr_active;
            std::function<void(RenderConfig&, unsigned)> calibrate;
            if (ready) {
                calibrate = [&host](RenderConfig& draft, unsigned) { host.calibrate_hdr(draft); };
            }
            rows.push_back(button_row("HDR CALIBRATION", {ready ? "CALIBRATE" : "-CALIBRATE"}, std::move(calibrate),
                                      ready                ? "MATCHES THE IMAGE TO THIS DISPLAY'S BRIGHTEST AND DARKEST LEVELS"
                                      : !state.hdr_in_use ? "APPLY HDR FIRST"
                                                           : waiting));
        }
    }
    // 10 bits a channel to an SDR display: smoother skies and shadows. An HDR picture is 10 bits already: not shown then.
    if (state.ten_bit_offered && !(render.hdr && state.hdr_offered)) {
        const bool waits = state.ten_bit_in_use && !state.ten_bit_active;
        rows.push_back({"10-BIT OUTPUT", render.ten_bit_output ? "ON" : "OFF",
                        [](RenderConfig& draft, int) { draft.ten_bit_output = !draft.ten_bit_output; },
                        render.ten_bit_output && waits ? "THE DISPLAY IS STILL USING 8-BIT OUTPUT"
                                                       : "SENDS 10-BIT COLOR TO THE DISPLAY FOR SMOOTHER SKIES AND SHADOWS"});
    }
    return rows;
}


}  // namespace galaxy::ui
