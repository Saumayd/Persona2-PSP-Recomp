#pragma once

#include <algorithm>

namespace p2_psp {

struct FramePacing {
    int subframes;  // host presents per guest flip
    double sub_hz;  // rate of those presents; one guest flip lasts subframes / sub_hz seconds
};

// framerate_mode: 0 = 30, 1 = 60, 2 = 120 FPS display. sim_hz: how often the game flips (30 for
// Persona 2, 60 for Persona 1). A flip is never given more than 1 / sim_hz, or the game slows down.
[[nodiscard]] constexpr FramePacing frame_pacing(int framerate_mode, double sim_hz) noexcept {
    const double display_hz = framerate_mode == 2 ? 120.0 : (framerate_mode == 1 ? 60.0 : 30.0);
    const int subframes = std::max(1, static_cast<int>(display_hz / sim_hz + 0.5));
    return {subframes, sim_hz * subframes};
}

} // namespace p2_psp
