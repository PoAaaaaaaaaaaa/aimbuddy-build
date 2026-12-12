#include "core/frame_sync.h"
#include "simulated_game.h"

using namespace simulation;

TEST(frame_sync_rejects_late_sequences_even_across_wrap) {
    FrameSync sync;
    sync.noteFrame(UINT32_MAX, 2 * kMs);
    sync.noteFrame(0, 3 * kMs);
    sync.noteFrame(UINT32_MAX - 1, 4 * kMs);
    CHECK(sync.sequence() == 0);
    sync.stepped(5 * kMs);
    CHECK(sync.lastLagNs() == 2 * kMs);
    sync.noteFrame(UINT32_MAX, 6 * kMs);
    CHECK(!sync.pending());
}

TEST(frame_sync_early_steps_preserve_the_fallback_and_respect_guard) {
    FrameSync sync;
    sync.stepped(0);
    int64_t tick = 8 * kMs;
    for (int n = 1; n <= 100; ++n) {
        const auto at = tick - 3 * kMs;
        sync.noteFrame(n, at);
        CHECK(sync.deadline(at, tick) == at);
        sync.stepped(at);
        tick = FrameSync::nextTick(tick, at, 8 * kMs);
        CHECK(sync.deadline(at, tick) == n * 8 * kMs);
        sync.stepped(tick);
        tick = FrameSync::nextTick(tick, tick, 8 * kMs);
    }
    sync.noteFrame(101, 801 * kMs);
    CHECK(sync.deadline(801 * kMs, tick) == 802 * kMs);
    sync.noteFrame(102, 802 * kMs);
    sync.stepped(802 * kMs);
    CHECK(sync.lastLagNs() == 0);
    CHECK(FrameSync::nextTick(tick, 950 * kMs, 8 * kMs) == 958 * kMs);
}

TEST(frame_sync_stale_wake_is_dropped_and_nearby_tick_is_guarded) {
    FrameSync sync;
    sync.noteFrame(1, 1 * kMs);
    CHECK(sync.deadline(50 * kMs, 56 * kMs) == 56 * kMs);
    CHECK(!sync.pending());
    sync.stepped(55 * kMs);
    CHECK(sync.deadline(55 * kMs, 56 * kMs) == 57 * kMs);
}

TEST(frame_sync_does_not_step_before_readiness) {
    FrameSync sync;
    sync.noteFrame(4, 50 * kMs);
    CHECK(!sync.due(49 * kMs));
    CHECK(sync.due(50 * kMs));
}

namespace {
Detection boxAt(float x, float height = 180.f) {
    return {x - 30.f, 540.f - height * .5f, 60.f, height, .9f};
}

float estimatedHeight(int intervalMs) {
    CameraMotion motion;
    auto settings = baseSettings();
    settings.zone = AimZone::kCenter;
    AimController controller(settings, &motion);
    controller.setCrosshair(1200, 540);
    Tracker tracker;
    const auto profile = ModelProfile::defaultsFor(1);
    for (int i = 0; i < 18; ++i) {
        const int capture = 100 + i * 32;
        const int arrival = capture + 48;
        Detection d = boxAt(1200, 80.f + i * 5.f);
        tracker.update(&d, 1, capture * kMs, nullptr, arrival * kMs);
        for (int t = 0; t < 32 && (i != 17 || t == 0); t += intervalMs)
            controller.step((arrival + t) * kMs, tracker, profile, PlayerInput());
    }
    return controller.telemetry().estimatedHeightPx;
}

bool switchesTo(float crosshair, bool feed) {
    CameraMotion motion;
    auto settings = baseSettings();
    settings.zone = AimZone::kCenter;
    AimController controller(settings, &motion);
    Tracker tracker;
    const auto profile = ModelProfile::defaultsFor(1);
    Detection boxes[] = {boxAt(1300), boxAt(1100)};
    for (int ms = 16; ms <= 96; ms += 16) tracker.update(boxes, 2, ms * kMs, nullptr);
    controller.setCrosshair(1300, 540);
    controller.step(96 * kMs, tracker, profile, PlayerInput());
    const int first = controller.lockedTrackId();
    CHECK(first > 0);
    controller.setCrosshair(crosshair, 540);
    for (int ms = 104; ms <= (feed ? 560 : 216); ms += 8) {
        if (feed && ms % 16 == 0) tracker.update(boxes, 2, ms * kMs, nullptr);
        controller.step(ms * kMs, tracker, profile, PlayerInput());
    }
    CHECK(controller.lockedTrackId() > 0);
    return first != controller.lockedTrackId();
}
} // namespace

TEST(aim_paired_snapshots_keep_matching_indices_when_boxes_fade) {
    Tracker tracker;
    Detection d[] = {boxAt(1100), boxAt(1300)};
    for (int ms = 16; ms <= 96; ms += 16) tracker.update(d, 2, ms * kMs, nullptr);
    tracker.update(d + 1, 1, 112 * kMs, nullptr);
    TrackView now[2], later[2];
    const int count = tracker.snapshotPair(112 * kMs, 600 * kMs, now, later, 2);
    CHECK(count == 2);
    for (int i = 0; i < count; ++i) {
        CHECK(now[i].id == later[i].id);
        CHECK(now[i].lastSeenNs == later[i].lastSeenNs);
        CHECK(later[i].opacity == 0.f);
    }
    CHECK(tracker.snapshotPair(112 * kMs, 112 * kMs, now, later, 1) == 1);
    CHECK_NEAR(now[0].centerX, later[0].centerX, .001f);
}

TEST(target_pick_ignores_stale_and_unconfirmed_secondary_boxes) {
    const auto profile = ModelProfile::defaultsFor(2);
    TrackView body;
    body.height = 180; body.width = 60; body.lastSeenNs = 80 * kMs;
    TrackView part;
    part.classId = 1; part.centerY = -72; part.height = 20; part.width = 20;
    part.opacity = 1; part.phase = TrackPhase::kTracked;
    CHECK(findHeadFor(body, &part, 1, profile) == nullptr);
    part.lastSeenNs = body.lastSeenNs;
    CHECK(findHeadFor(body, &part, 1, profile) == &part);
    part.phase = TrackPhase::kTentative;
    CHECK(findHeadFor(body, &part, 1, profile) == nullptr);
    part.phase = TrackPhase::kCoasting;
    CHECK(findHeadFor(body, &part, 1, profile) == nullptr);
}

TEST(aim_distance_is_independent_of_control_ticks_between_late_detections) {
    const float sparse = estimatedHeight(32), dense = estimatedHeight(4);
    CHECK(sparse > 140.f);
    CHECK_NEAR(sparse, dense, .01f);
}

TEST(target_pick_repeated_ticks_are_not_new_evidence) {
    CHECK(!switchesTo(1110, false));
    CHECK(switchesTo(1110, true));
}

TEST(target_pick_accepts_sustained_advantage_but_rejects_a_close_tie) {
    CHECK(switchesTo(1180, true));
    CHECK(!switchesTo(1196, true));
}

TEST(target_pick_ranks_the_same_observed_point_it_follows) {
    CameraMotion motion;
    auto settings = baseSettings();
    settings.zone = AimZone::kHead;
    AimController controller(settings, &motion);
    controller.setCrosshair(1200, 465);
    Tracker tracker;
    Detection boxes[] = {boxAt(1240), boxAt(1150), {1253,455,20,20,.95f,1}, {1163,455,20,20,.95f,1}};
    for (int ms = 16; ms <= 96; ms += 16) tracker.update(boxes, 4, ms * kMs, nullptr);
    controller.step(96 * kMs, tracker, ModelProfile::defaultsFor(2), PlayerInput());
    CHECK(controller.telemetry().aimUsedDetectedHead);
    CHECK_NEAR(controller.telemetry().errorX, -27.f, .1f);
}
