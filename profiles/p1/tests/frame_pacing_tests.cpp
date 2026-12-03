// Presentation must never give a guest flip more time than the game's own flip rate (sim_hz),
// or the simulation and its audio fall behind real time.
#include "p2_frame_pacing.hpp"

#include <cstdio>

namespace {
int failures = 0;

void expect(int framerate_mode, double sim_hz, int subframes, double sub_hz) {
    const auto p = p2_psp::frame_pacing(framerate_mode, sim_hz);
    if (p.subframes != subframes || p.sub_hz != sub_hz) {
        std::printf("FAIL: mode=%d sim_hz=%g -> subframes=%d sub_hz=%g, want %d %g\n", framerate_mode, sim_hz,
            p.subframes, p.sub_hz, subframes, sub_hz);
        ++failures;
    }
}
} // namespace

int main() {
    // Persona 2 (30 Hz flips): unchanged from the original hardcoded table.
    expect(0, 30.0, 1, 30.0);
    expect(1, 30.0, 2, 60.0);
    expect(2, 30.0, 4, 120.0);
    // Persona 1 (60 Hz flips): one flip never gets more than 1/60 s.
    expect(0, 60.0, 1, 60.0);
    expect(1, 60.0, 1, 60.0);
    expect(2, 60.0, 2, 120.0);
    if (failures == 0) std::printf("PASS\n");
    return failures == 0 ? 0 : 1;
}
