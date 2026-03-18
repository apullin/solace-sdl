#include "platform.h"
#include <cstdio>

void Disk_Render() {
    if (!g_platform.showDisk) return;

    ImGui::SetNextWindowSize(ImVec2(450, 350), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Disk Factory", &g_platform.showDisk)) {
        if (ImGui::BeginTabBar("DiskTabs")) {
            for (int drive = 0; drive < 4; drive++) {
                char label[16];
                snprintf(label, sizeof(label), "Drive %c", 'A' + drive);
                if (ImGui::BeginTabItem(label)) {
                    ImGui::Text("Northstar Disk Drive %c", 'A' + drive);
                    ImGui::Separator();
                    ImGui::Text("Status: Empty");
                    ImGui::Separator();

                    if (ImGui::Button("Load Image...")) {
                        // TODO: file dialog
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("New Disk")) {
                        // TODO: create new disk
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Eject")) {
                        // TODO: eject disk
                    }

                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

extern "C" void UI_DiskNotify(int unit, int state) {
    // Disk state change notification from core
    (void)unit;
    (void)state;
}
