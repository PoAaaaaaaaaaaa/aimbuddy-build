#include "test_harness.h"
#include "core/frame_cadence.h"
using namespace aimbuddy;

TEST(thermal_pacing_absorbs_sleep_jitter_instead_of_accumulating_it) {
    FrameDeadline clock;
    const int64_t start = 1'000'000'000;
    CHECK(clock.take(start) == start);
    int64_t now = start;
    for (int i = 1; i <= 1200; ++i) {
        now += kSustainedFrameNs;
        CHECK(clock.take(now + (i % 7) * 25'000) == start + i * kSustainedFrameNs);
    }
}
TEST(thermal_pacing_skips_expired_slots_without_a_catchup_burst) {
    FrameDeadline clock;
    const int64_t start = 1'000'000'000;
    clock.take(start);
    const int64_t late = start + 17 * kSustainedFrameNs + 2'000'000;
    const auto deadline = clock.take(late);
    CHECK(deadline >= late);
    CHECK(deadline - late < kSustainedFrameNs);
    CHECK(clock.take(deadline) == deadline + kSustainedFrameNs);
}
TEST(thermal_admission_keeps_jittered_120_hz_captures) {
    FrameAdmission gate;
    int kept = 0;
    for (int i = 0; i < 1200; ++i)
        kept += gate.accept(1'000'000'000LL + i * kSustainedFrameNs + (i % 3 - 1) * 80'000);
    CHECK(kept == 1200);
}
TEST(thermal_admission_does_not_process_165_or_240_frames_per_second) {
    for (int rate : {165, 240}) {
        FrameAdmission gate;
        int kept = 0;
        for (int i = 0; i < rate * 10; ++i)
            kept += gate.accept(1'000'000'000LL + i * (1'000'000'000LL / rate));
        CHECK(kept >= 1199 && kept <= 1201);
    }
}
TEST(thermal_admission_does_not_drop_a_slow_source_or_replay_old_frames) {
    FrameAdmission gate;
    for (int i = 0; i < 300; ++i) CHECK(gate.accept(1'000'000'000LL + i * 33'333'333LL));
    CHECK(!gate.accept(1'000'000'000));
    CHECK(gate.accept(30'000'000'000));
    CHECK(!gate.accept(30'000'000'000));
}
TEST(thermal_metrics_use_real_intervals_and_report_a_stalled_renderer) {
    FrameCadence cadence;
    CHECK(cadence.stats(1'000'000'000).fps == 0);
    for (int i = 0; i <= 120; ++i) cadence.record(1'000'000'000LL + i * kSustainedFrameNs);
    const auto stats = cadence.stats(2'000'000'000);
    CHECK_NEAR(stats.fps, 120, .01);
    CHECK_NEAR(stats.p95Ms, 8.333333, .001);
    CHECK(stats.latePercent == 0);
    CHECK(cadence.stats(3'000'000'000).fps == 0);
}
TEST(thermal_metrics_do_not_present_a_target_fps_as_a_measurement) {
    FrameCadence cadence;
    for (int i = 0; i <= 60; ++i) cadence.record(1'000'000'000LL + i * 16'666'667LL);
    const auto stats = cadence.stats(2'000'000'100);
    CHECK_NEAR(stats.fps, 60, .01);
    CHECK_NEAR(stats.p95Ms, 16.666667, .001);
    CHECK_NEAR(stats.latePercent, 100, .001);
}

TEST(detection_clock_holds_120_under_jitter_and_faster_input) {
    for (int hz : {120, 144, 165, 240}) {
        DetectionClock clock;
        int64_t first = 1'000'000'000, start = 0;
        int launches = 0;
        for (int i=0; i<10*hz; ++i) {
            const int64_t arrival = first + i*1'000'000'000LL/hz + (i%4)*400'000;
            if (i+1 < 10*hz && first + (i+1)*1'000'000'000LL/hz + ((i+1)%4)*400'000 <= clock.dueNs()) continue;
            start = std::max(arrival, clock.dueNs());
            clock.started(start);
            ++launches;
        }
        CHECK(launches >= 1200 && launches <= 1201);
        CHECK_NEAR((launches-1)*1e9 / (start-first),120,.04);
    }
}
TEST(detection_clock_does_not_add_sleep_to_an_over_budget_network) {
    DetectionClock clock;
    int64_t now = 1'000'000'000;
    for(int i=0;i<1000;++i) {
        CHECK(clock.dueNs() <= now);
        clock.started(now);
        now += 11'000'000;
    }
    now += 400'000'000;
    clock.started(now);
    CHECK(clock.dueNs() == now + kSustainedFrameNs);
}
TEST(detection_completed_rate_does_not_average_reciprocals) {
    FrameCadence results;
    const int64_t at = 1'000'000'000;
    for(int i=0;i<=120;++i) results.record(at + i*kSustainedFrameNs + (i%2)*3'000'000);
    const auto sample=results.stats(at+120*kSustainedFrameNs);
    CHECK_NEAR(sample.fps,120,.01);
    CHECK_NEAR(sample.p95Ms,11.3333,.001);
}
