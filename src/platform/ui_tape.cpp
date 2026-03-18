#include "platform.h"
#include <cstdio>

void Tape_Render() {
    for (int unit = 0; unit < 2; unit++) {
        if (!g_platform.showTape[unit]) continue;

        char title[32];
        snprintf(title, sizeof(title), "Tape %d", unit + 1);

        ImGui::SetNextWindowSize(ImVec2(300, 200), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(title, &g_platform.showTape[unit])) {
            ImGui::Text("Virtual Tape Unit %d", unit + 1);
            ImGui::Separator();

            // Transport controls
            if (ImGui::Button("Play")) {
                // TODO: Sys_SetTapeProp play
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop")) {
                // TODO: Sys_SetTapeProp stop
            }
            ImGui::SameLine();
            if (ImGui::Button("Rewind")) {
                // TODO: Sys_SetTapeProp rewind
            }
            ImGui::SameLine();
            if (ImGui::Button("FF")) {
                // TODO: Sys_SetTapeProp fast forward
            }

            ImGui::Separator();

            if (ImGui::Button("Load...")) {
                // TODO: file dialog + Sys_TapeFile(unit, VTF_LoadTape, filename)
            }
            ImGui::SameLine();
            if (ImGui::Button("Eject")) {
                Sys_TapeFile(unit, VTF_EjectTape, nullptr);
            }
            ImGui::SameLine();
            if (ImGui::Button("New")) {
                Sys_TapeFile(unit, VTF_NewTape, nullptr);
            }
        }
        ImGui::End();
    }
}

extern "C" void UI_TapeNotify(int unit, int event, int param) {
    // Tape state change notification from core
    // TODO: update UI state
    (void)unit;
    (void)event;
    (void)param;
}
