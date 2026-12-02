#pragma once

#include <algorithm>
#include <array>
#include <chrono>

namespace hoi5 {

class SimulationClock {
    using Clock = std::chrono::steady_clock;
    static constexpr std::array hoursPerTick{1, 2, 4, 8, 24};
    double accumulator{};
    // 1 January 2000 was a Saturday. The first market opens Monday.
    int nextMarketHour = 48;

public:
    template<class Archive> void saveFields(Archive& archive) { archive(accumulator,nextMarketHour,elapsedHours,tickCount,marketTickCount,pendingMarketTicks,speed,paused); }
    int elapsedHours{};
    int tickCount{};
    int marketTickCount{};
    int pendingMarketTicks{};
    int speed = 1;
    bool paused = true;

    int nextMarketExecutionHour() const { return nextMarketHour; }
    // Diagnostic campaign snapshots must restore the private market cursor too.
    void resumeAtHour(int hours) {
        elapsedHours=std::max(0,hours);accumulator=0.;pendingMarketTicks=0;
        marketTickCount=elapsedHours<48?0:1+(elapsedHours-48)/168;
        nextMarketHour=48+marketTickCount*168;
        tickCount=elapsedHours/6;
    }

    void setPaused(bool value) {
        paused = value;
        if (paused) accumulator = 0;
    }

    void togglePause() { setPaused(!paused); }
    void setSpeed(int value) { speed = std::clamp(value,1,5); }
    void changeSpeed(int delta) { setSpeed(speed+delta); }

    // Cosmetic mission seconds retain their real-time duration at every speed,
    // but follow both the simulation pause and the blocking Escape menu.
    double airVisualDelta(double frameSeconds, bool menuOpen) const {
        return paused || menuOpen ? 0. : std::clamp(frameSeconds,0.,.05);
    }

    template<class Step>
    void update(double deltaTime, Step step) {
        if (paused) return;
        accumulator = std::min(accumulator + deltaTime, .5);
        const int hours = hoursPerTick[speed - 1];
        const int hoursPerStep = hours / ((hours + 5) / 6);
        const double secondsPerStep = .25 * hoursPerStep / hours;
        const int ticks = std::min(16, int((accumulator + 1e-10) / secondsPerStep));
        const auto started = Clock::now();
        for (int i = 0; i < ticks && !paused; ++i) {
            if (i && Clock::now() - started >= std::chrono::milliseconds(8)) break;
            accumulator = std::max(0., accumulator - secondsPerStep);
            ++tickCount;
            int remaining = hoursPerStep;
            while (remaining > 0 && !paused) {
                const int duration = std::min({6, remaining, 24 - elapsedHours % 24});
                elapsedHours += duration;
                if (elapsedHours == nextMarketHour) {
                    ++pendingMarketTicks;
                    ++marketTickCount;
                    nextMarketHour += 7 * 24;
                }
                step(duration);
                remaining -= duration;
            }
        }
    }
};

}
