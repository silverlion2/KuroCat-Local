#pragma once
#include <algorithm>

// Only aggregate duration and one last-activity time are retained. No input value,
// key identifier, ordered event history, or per-key statistics can enter this type.
class TypingActivity {
public:
    void tick(double now) {
        if (lastTick_ >= 0.0 && lastInput_ >= 0.0 && now >= lastTick_) {
            const double end = std::min(now, lastInput_ + ActiveWindowSeconds);
            const double begin = std::max(lastTick_, lastInput_);
            activeSeconds_ += std::max(0.0, end - begin);
        }
        if (started_ < 0.0) started_ = now;
        lastTick_ = now;
    }
    void signalTyping(double now) {
        tick(now);
        lastInput_ = now;
    }
    void pause(double now) {
        tick(now);
        lastInput_ = -1.0;
        idleSince_ = now;
    }
    double activeSeconds() const { return activeSeconds_; }
    double idleSeconds(double now) const {
        const double base = lastInput_ >= 0.0 ? lastInput_ : std::max(started_, idleSince_);
        return base >= 0.0 ? std::max(0.0, now - base) : 0.0;
    }
    static constexpr double ActiveWindowSeconds = 2.0;
private:
    double activeSeconds_ = 0.0;
    double lastTick_ = -1.0;
    double lastInput_ = -1.0;
    double started_ = -1.0;
    double idleSince_ = -1.0;
};
