#include "core/panel_pose.h"
#include "test_harness.h"

using aimbuddy::PanelPose;

TEST(overlay_lean_level_and_invalid_sizes_stay_flat) {
    CHECK(!PanelPose::fit(320,240,640,480,0,0).active());
    CHECK(!PanelPose::fit(320,240,0,480,30,10).active());
    CHECK(!PanelPose::fit(320,240,640,480,NAN,10).active());
}

TEST(overlay_lean_opposes_roll_and_compensates_for_the_far_edge) {
    CHECK(PanelPose::fit(0,0,640,480,20,0).b < 0);
    CHECK(PanelPose::fit(0,0,640,480,-20,0).b > 0);
    CHECK(PanelPose::fit(0,0,640,480,0,30).perspective > 0);
    CHECK(PanelPose::fit(0,0,640,480,0,-30).perspective < 0);
}

TEST(overlay_lean_bounds_and_touch_round_trip_for_both_orientations) {
    for (float w : {480.f, 1600.f}) for (float roll : {-90.f, -12.f, 0.f, 17.f, 90.f}) {
        for (float pitch : {-90.f, 0.f, 35.f, 90.f}) {
            const auto p = PanelPose::fit(w / 2, 540, w, 960, roll, pitch);
            for (float dx : {-w / 2, 0.f, w / 2}) for (float dy : {-480.f, 0.f, 480.f}) {
                float z = 1 + dy * p.perspective;
                float x = p.cx + (p.a * dx - p.b * dy) / z;
                float y = p.cy + (p.b * dx + p.a * dy) / z;
                CHECK(std::abs(x - p.cx) <= w / 2 + .001f);
                CHECK(std::abs(y - p.cy) <= 480.001f);
                CHECK(p.unproject(x, y));
                CHECK_NEAR(x, p.cx + dx, .001f);
                CHECK_NEAR(y, p.cy + dy, .001f);
            }
        }
    }
}
