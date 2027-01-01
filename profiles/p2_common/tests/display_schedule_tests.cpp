#include "p2_display_schedule.hpp"

#include <cmath>
#include <iostream>

int main() {
    using namespace std::chrono_literals;
    using p2_psp::DisplaySchedule;

    const DisplaySchedule::Time start{};
    for (const auto period : {33'333us, 16'666us, 8'333us}) {
        DisplaySchedule schedule;
        if (schedule.take_due(start, period)) return 1;
        schedule.latch(start);
        const auto first = schedule.take_due(start, period);
        if (first != start || schedule.next() != start + period) return 2;

        const float expected = static_cast<float>(period.count()) / 33'333.0f;
        if (std::abs(schedule.interpolation(*first, period, 33'333us) - expected) > 0.001f) return 3;
        if (schedule.take_due(start + period - 1us, period)) return 4;

        const auto late = start + period * 4 + 1us;
        if (schedule.take_due(late, period) != start + period * 4 ||
            schedule.take_due(late, period) || schedule.next() != start + period * 5) return 5;
        if (schedule.interpolation(late, period, 33'333us) != 1.0f) return 6;

        schedule.latch(late);
        if (schedule.next() != start + period * 5) return 7;
        schedule.reset();
        if (schedule.next() || schedule.take_due(late, period)) return 8;
        schedule.latch(late);
        if (schedule.take_due(late, period) != late) return 9;
    }

    // Dynamic guest cadence tracking: 60 Hz guest -> 120 Hz display generates t=0.50 midpoints.
    {
        DisplaySchedule fg60;
        const DisplaySchedule::Time t0{};
        for (int i = 0; i < 16; ++i) fg60.latch(t0 + 16'667us * i);
        if (std::abs(static_cast<float>(fg60.guest_period().count()) - 16'667.0f) > 500.0f) return 14;
        const auto mid_t = fg60.interpolation_auto(t0 + 16'667us * 15, 8'333us);
        if (mid_t < 0.45f || mid_t > 0.55f) return 15;
    }

    p2_psp::DisplayPollGuard polls;
    // Separate readers, even at the same address, must not delay one another.
    if (polls.should_yield(1, 1, 12) || polls.should_yield(1, 2, 12) ||
        polls.should_yield(1, 2, 16) || polls.should_yield(1, 2, 16)) return 10;
    if (polls.should_yield(2, 2, 16) || polls.should_yield(2, 2, 16)) return 11;
    if (!polls.should_yield(2, 2, 16) || polls.should_yield(2, 2, 16)) return 12;
    for (unsigned i = 0; i < 64; ++i) {
        if (polls.should_yield(3, 2, i % 2) != (i == 63)) return 13;
    }

    std::cout << "Display scheduling and guest polling passed.\n";
}
