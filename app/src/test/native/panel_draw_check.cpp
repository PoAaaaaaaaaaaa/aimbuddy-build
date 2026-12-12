// Headless check: builds draw frames of the overlay panel with ImGui's error recovery on, which is
// exactly what aborts on the phone when a style push/pop pair is unbalanced. Every page is drawn so a
// new control that leaks a style push is caught here instead of at runtime.
#include <cstdio>
#include <string>
#include "imgui/imgui.h"
#include "renderer/origin_menu.h"
#include "settings/settings_store.h"

namespace {
aimbuddy::origin::Runtime runtime() {
    aimbuddy::origin::Runtime r;
    r.running = true;
    r.colourDetection = false;
    r.helperConnected = true;
    r.fingerDown = false;
    r.targets = 2;
    r.inputSize = 384;
    r.classes = 4;
    r.detectionFps = 12.5f;
    r.renderFps = 60.0f;
    r.frameAgeMs = 18.0f;
    r.inferenceMs = 9.5f;
    r.modelName = "yolo26s";
    r.backend = "NPU (QNN)";
    r.backendNote = "timing confirmed";
    r.captureRoute = "Root";
    r.touchStatus = "Connected";
    r.version = "0.3.7";
    return r;
}

// Two draws per page: a page that leaks a push aborts on the frame that follows it.
void drawFrames(aimbuddy::origin::Page page, bool dark, bool legacySettings) {
    aimbuddy::origin::State state;
    state.page = page;
    aimbuddy::Settings s;
    if (legacySettings) {
        // A settings file written before the gallery existed: no wallpaper index, no glass strength.
        s = aimbuddy::SettingsStore::parse("confidence=0.5\nshowLabels=0\n");
    }
    s.overlayDark = dark;
    const aimbuddy::origin::Runtime r = runtime();
    float scroll = 0.0f;
    for (int frame = 0; frame < 3; ++frame) {
        ImGui::NewFrame();
        aimbuddy::origin::Draw(state, s, r, ImGui::GetIO().DisplaySize, 3.0f, ImVec2(12.0f, 24.0f), 1.0f, scroll);
        ImGui::EndFrame();
    }
    std::printf("page %d dark=%d legacy=%d ok\n", static_cast<int>(page), dark, legacySettings);
}
}  // namespace

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1080.0f, 2400.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();

    for (int page = 0; page < static_cast<int>(aimbuddy::origin::Page::Count); ++page) {
        for (int dark = 0; dark < 2; ++dark) {
            for (int legacy = 0; legacy < 2; ++legacy) {
                drawFrames(static_cast<aimbuddy::origin::Page>(page), dark != 0, legacy != 0);
            }
        }
    }
    std::printf("no assertion\n");
    ImGui::DestroyContext();
    return 0;
}