#include "platform.h"

void Options_Render() {
    if (!g_platform.showOptions) return;

    ImGui::SetNextWindowSize(ImVec2(400, 350), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Options", &g_platform.showOptions)) {
        if (ImGui::BeginTabBar("OptionsTabs")) {
            if (ImGui::BeginTabItem("DIP Switches")) {
                // TODO: implement DIP switch controls
                ImGui::Text("DIP Switch configuration - TODO");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Display")) {
                // TODO: display options
                ImGui::Text("Display options - TODO");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Audio")) {
                // TODO: audio options
                ImGui::Text("Audio options - TODO");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tapes")) {
                // TODO: tape options
                ImGui::Text("Tape options - TODO");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Northstar Disk")) {
                // TODO: disk options
                ImGui::Text("Northstar Disk options - TODO");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}
