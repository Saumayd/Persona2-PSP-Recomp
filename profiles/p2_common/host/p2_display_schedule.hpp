#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace p2_psp {

// A busy loop needs to yield so virtual time can advance. Ordinary reads by
// the game and the CRI worker in the same vblank must not count as a loop.
struct DisplayPollGuard {
    std::uint64_t vblank{UINT64_MAX};
    std::uint32_t total{};
    std::int32_t uid{};
    std::uint32_t caller{};
    unsigned consecutive{};

    [[nodiscard]] bool should_yield(std::uint64_t now, std::int32_t thread, std::uint32_t ra) noexcept {
        if (vblank != now) {
            vblank = now;
            total = 0;
            consecutive = 0;
        }
        if (uid != thread || caller != ra) {
            uid = thread;
            caller = ra;
            consecutive = 0;
        }
        ++total;
        ++consecutive;
        // Bound loops that alternate between more than one polling site.
        if (consecutive < 3 && total < 64) return false;
        total = 0;
        consecutive = 0;
        return true;
    }
};

class DisplaySchedule {
public:
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    using Period = std::chrono::microseconds;

    void reset() noexcept {
        next_.reset();
        latch_.reset();
        last_latch_.reset();
        guest_period_ = Period{33'333};
    }

    void latch(Time now) noexcept {
        if (last_latch_) {
            const auto dt = std::chrono::duration_cast<Period>(now - *last_latch_);
            // Track real guest frame cadence (supports 30 Hz, 60 Hz, or variable rates cleanly).
            if (dt >= Period{4'000} && dt <= Period{100'000}) {
                const double blended = static_cast<double>(guest_period_.count()) * 0.75 +
                                       static_cast<double>(dt.count()) * 0.25;
                guest_period_ = Period{static_cast<std::int64_t>(blended + 0.5)};
            }
        }
        last_latch_ = now;
        latch_ = now;
        if (!next_) next_ = now;
    }

    [[nodiscard]] Period guest_period() const noexcept { return guest_period_; }
    [[nodiscard]] std::optional<Time> next() const noexcept { return next_; }

    void backoff(Time now, Period period) noexcept {
        next_ = now + period;
    }

    [[nodiscard]] std::optional<Time> take_due(Time now, Period period) noexcept {
        if (!next_ || *next_ > now) return std::nullopt;
        // After a stall, present once for the latest slot and keep the original phase.
        const Time slot = *next_ + period * ((now - *next_) / period);
        next_ = slot + period;
        return slot;
    }

    [[nodiscard]] float interpolation(Time slot, Period display_period, Period guest_period) const noexcept {
        if (!latch_ || display_period >= guest_period) return 1.0f;
        const auto elapsed = std::chrono::duration<float>(slot - *latch_ + display_period).count();
        return std::clamp(elapsed / std::chrono::duration<float>(guest_period).count(), 0.0f, 1.0f);
    }

    [[nodiscard]] float interpolation_auto(Time slot, Period display_period) const noexcept {
        return interpolation(slot, display_period, guest_period_);
    }

private:
    std::optional<Time> next_;
    std::optional<Time> latch_;
    std::optional<Time> last_latch_;
    Period guest_period_{33'333};
};

} // namespace p2_psp
