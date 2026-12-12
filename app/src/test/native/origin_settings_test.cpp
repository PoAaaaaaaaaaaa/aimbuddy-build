#include <cstdint>
#include <limits>
#include "settings/settings_store.h"
#include "test_harness.h"
using namespace aimbuddy;

TEST(origin_ui_preferences_are_persistent_and_legacy_settings_remain_readable) {
    Settings s;
    s.showBoxes=false;s.overlayDark=true;s.overlayLocked=true;s.panelImage=6;s.panelGlass=.68f;s.overlayScale=1.2f;s.overlayOpacity=.75f;s.overlayX=.3f;s.overlayY=.8f;
    Settings r=SettingsStore::parse(SettingsStore::serialize(s));
    CHECK(!r.showBoxes && r.overlayDark && r.overlayLocked);
    CHECK(r.panelImage==6);CHECK_NEAR(r.panelGlass,.68,1e-6);
    CHECK_NEAR(r.overlayScale,1.2,1e-6);CHECK_NEAR(r.overlayOpacity,.75,1e-6);
    CHECK_NEAR(r.overlayX,.3,1e-6);CHECK_NEAR(r.overlayY,.8,1e-6);
    r=SettingsStore::parse("confidence=0.5\nshowLabels=0\n");
    CHECK(r.showBoxes && !r.showLabels);CHECK(!r.overlayDark);CHECK(r.overlayX==-1 && r.overlayY==-1);
}
TEST(origin_ui_clamps_window_position_size_and_opacity) {
    Settings s;s.overlayScale=99;s.overlayOpacity=-4;s.panelImage=99;s.panelGlass=99;s.overlayX=4;s.overlayY=-6;s.clamp();
    CHECK_NEAR(s.overlayScale,1.35,1e-6);CHECK_NEAR(s.overlayOpacity,.65,1e-6);
    CHECK(s.panelImage==6);CHECK_NEAR(s.panelGlass,.9,1e-6);
    CHECK(s.overlayX==1 && s.overlayY==-1);
    s.overlayScale=std::numeric_limits<float>::quiet_NaN();s.overlayOpacity=s.overlayScale;s.panelGlass=s.overlayScale;s.overlayX=s.overlayScale;s.overlayY=s.overlayScale;s.clamp();
    CHECK(s.overlayScale==1.0f && s.overlayOpacity>.9f);CHECK_NEAR(s.panelGlass,.52,1e-6);CHECK(s.overlayX==-1 && s.overlayY==-1);
}
TEST(origin_ui_edit_does_not_erase_concurrent_learned_values) {
    SettingsStore store;Settings before=store.get(),edit=before;edit.showBoxes=false;edit.overlayScale=1.3f;
    store.update([](Settings& s){s.learnedGainX=2.5f;s.learnedConfidence=.8f;});
    store.applyEdit(before,edit);auto r=store.get();CHECK(!r.showBoxes);CHECK_NEAR(r.overlayScale,1.3,1e-6);CHECK_NEAR(r.learnedGainX,2.5,1e-6);
}
TEST(origin_ui_reset_does_not_change_language_or_auto_enable_assist) {
    Settings s;s.language=1;s.overlayDark=true;s.showBoxes=false;s.assistEnabled=true;s.overlayScale=1.3f;
    auto r=s.resetKeepingLanguage();CHECK(r.language==1);CHECK(r.showBoxes);CHECK(!r.assistEnabled);CHECK(!r.overlayDark);CHECK(r.overlayScale==1.0f);
}

TEST(panel_gallery_selection_is_persisted_and_clamped) {
    Settings original;
    original.panelImage = 6;
    const Settings restored = SettingsStore::parse(SettingsStore::serialize(original));
    CHECK(restored.panelImage == 6);
    CHECK(SettingsStore::parse("panelImage=-4\n").panelImage == 0);
    CHECK(SettingsStore::parse("panelImage=999\n").panelImage == 6);
}
TEST(panel_gallery_uses_the_first_image_when_loading_old_settings) {
    CHECK(SettingsStore::parse("overlayDark=1\n").panelImage == 0);
}
TEST(panel_glass_opacity_is_persisted_and_clamped) {
    Settings original;
    original.panelGlass = .55f;
    const Settings restored = SettingsStore::parse(SettingsStore::serialize(original));
    CHECK_NEAR(restored.panelGlass, .55f, 1e-6);
    CHECK_NEAR(SettingsStore::parse("panelGlass=0.1\n").panelGlass, .25f, 1e-6);
    CHECK_NEAR(SettingsStore::parse("panelGlass=9\n").panelGlass, .9f, 1e-6);
}