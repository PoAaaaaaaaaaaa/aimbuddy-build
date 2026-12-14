#ifndef AIMBUDDY_CORE_FRAME_CADENCE_H
#define AIMBUDDY_CORE_FRAME_CADENCE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace aimbuddy {

constexpr int kSustainedFps = 120;
constexpr int64_t kSustainedFrameNs = 1'000'000'000LL / kSustainedFps;

// Absolute deadlines absorb ordinary sleep jitter instead of adding it to every frame.
// A long stall skips expired slots; it never asks the renderer to burst through a backlog.
class FrameDeadline {
public:
    explicit FrameDeadline(int64_t periodNs = kSustainedFrameNs) : period_(std::max<int64_t>(1, periodNs)) {}
    void reset() { next_ = 0; }
    int64_t take(int64_t nowNs) {
        if (next_ == 0) next_ = nowNs;
        if (nowNs - next_ >= period_) {
            next_ += ((nowNs - next_ + period_ - 1) / period_) * period_;
        }
        const int64_t deadline = next_;
        next_ += period_;
        return deadline;
    }
private:
    int64_t period_;
    int64_t next_ = 0;
};

// Only the detection worker owns this clock. Never reject an early capture:
// keep the newest one until the next start. Overruns can start immediately,
// but after a missed period we don't replay expired inference slots.
class DetectionClock {
public:
    int64_t dueNs() const { return next_; }
    void started(int64_t nowNs) {
        if (!next_ || nowNs - next_ >= kSustainedFrameNs) next_ = nowNs;
        next_ += kSustainedFrameNs;
    }
private:
    int64_t next_ = 0;
};

// Sample a faster source on a fixed time grid. Resetting the deadline to now+period
// after every frame halves a nominal 120 Hz stream as soon as one frame is slightly early.
class FrameAdmission {
public:
    explicit FrameAdmission(int64_t periodNs = kSustainedFrameNs) : period_(std::max<int64_t>(1, periodNs)) {}
    void reset() { next_ = 0; last_ = 0; }
    bool accept(int64_t nowNs) {
        if (nowNs <= 0 || (last_ != 0 && nowNs <= last_)) return false;
        if (next_ != 0 && nowNs + period_ / 16 < next_) return false;
        if (next_ == 0 || nowNs - next_ > period_) next_ = nowNs + period_;
        else next_ += period_;
        last_ = nowNs;
        return true;
    }
private:
    int64_t period_;
    int64_t next_ = 0;
    int64_t last_ = 0;
};

// Fixed-size, allocation-free timing window. Record successful EGL submissions separately
// from render-loop ticks: neither is the game's FPS or proof of physical presentation.
class FrameCadence {
public:
    struct Stats { float fps = 0; float p95Ms = 0; float latePercent = 0; };
    void reset() { count_ = 0; head_ = 0; }
    void record(int64_t nowNs) {
        if (count_ && nowNs <= at(0)) return;
        stamps_[head_] = nowNs;
        head_ = (head_ + 1) % stamps_.size();
        count_ = std::min(count_ + 1, stamps_.size());
    }
    Stats stats(int64_t nowNs) const {
        Stats result;
        if (count_ < 2 || nowNs - at(0) > 250'000'000LL) return result;
        std::array<int64_t, 256> gaps{};
        size_t n = 0, late = 0;
        for (size_t i = 1; i < count_ && nowNs - at(i) <= 1'000'000'000LL; ++i) {
            const int64_t gap = at(i - 1) - at(i);
            gaps[n++] = gap;
            if (gap > kSustainedFrameNs * 3 / 2) ++late;
        }
        if (!n) return result;
        const int64_t span = at(0) - at(n);
        result.fps = static_cast<float>(n * 1e9 / static_cast<double>(span));
        std::sort(gaps.begin(), gaps.begin() + n);
        const size_t rank = (95 * n + 99) / 100 - 1;
        result.p95Ms = static_cast<float>(gaps[rank]) * 1e-6f;
        result.latePercent = static_cast<float>(late) * 100.0f / static_cast<float>(n);
        return result;
    }
private:
    int64_t at(size_t age) const { return stamps_[(head_ + stamps_.size() - 1 - age) % stamps_.size()]; }
    std::array<int64_t, 256> stamps_{};
    size_t count_ = 0, head_ = 0;
};

} // namespace aimbuddy
#endif
