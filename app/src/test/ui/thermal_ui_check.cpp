#include "renderer/origin_menu.h"
#include "imgui/imgui_internal.h"
#include <cstdio>

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*) {}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID, const char*, ImGuiItemStatusFlags) {}
void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return "test"; }

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1600, 1000);
    io.DeltaTime = 1.0f / 120;
    io.Fonts->AddFontDefault();
    unsigned char* pixels; int w, h;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    io.Fonts->SetTexID(1);
    aimbuddy::Settings settings;
    settings.language = 0;
    aimbuddy::origin::State state;
    aimbuddy::origin::Runtime runtime;
    float scroll = 0;
    int vertices[4]{};
    for (int tier=0; tier<4; ++tier) {
        runtime.thermalTier = tier;
        for(int repeat=0;repeat<2;++repeat) {
            ImGui::NewFrame();
            aimbuddy::origin::Draw(state, settings, runtime, io.DisplaySize, 1.0f, ImVec2(20,20), 1.0f, scroll);
            ImGui::Render();
        }
        vertices[tier] = ImGui::GetDrawData()->TotalVtxCount;
        std::printf("Thermal tier %d: %d vertices\n",tier,vertices[tier]);
    }
    const bool lean = vertices[1] < vertices[0] && vertices[2] <= vertices[1] && vertices[3] <= vertices[1];
    // All 7 pages render at every tier, in portrait and landscape, with all image slots present.
    int draws=0;
    for(auto viewport : {ImVec2(1080,2400),ImVec2(2400,1080)})
      for(int tier=0;tier<4;++tier) for(int page=0;page<7;++page) {
        runtime.thermalTier=tier;
        runtime.thermalStatus=tier;
        runtime.batteryC=40;
        runtime.thermalHeadroom=.8f;
        runtime.displayHz=120;
        state.page=static_cast<aimbuddy::origin::Page>(page);
        state.panelImages.fill(2);
        io.DisplaySize=viewport;
        for(int n=0;n<2;++n) {
          ImGui::NewFrame();
          const auto result=aimbuddy::origin::Draw(state,settings,runtime,viewport,2.0f,ImVec2(0,0),2.0f,scroll);
          ImGui::Render();
          if(result.bounds.x<0 || result.bounds.y<0 || result.bounds.z>viewport.x || result.bounds.w>viewport.y || ImGui::GetDrawData()->TotalVtxCount<=0) return 2;
          ++draws;
        }
      }
    ImGui::DestroyContext();
    std::printf("%d geometry/render checks; fewer vertices while warm: %s\n",draws,lean?"yes":"no");
    return lean?0:1;
}