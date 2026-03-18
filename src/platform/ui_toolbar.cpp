#include "platform.h"
#include <cstdio>

void Toolbar_Render() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Load Program...")) {
                // TODO: file dialog
            }
            if (ImGui::MenuItem("Load ROM...")) {
                // TODO: file dialog
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Disk Factory...")) {
                g_platform.showDisk = true;
            }
            if (ImGui::MenuItem("Run Script...")) {
                // TODO: file dialog
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Snapshot")) {
                // TODO: screenshot
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                g_platform.running = false;
                SDL_Event quit;
                quit.type = SDL_QUIT;
                SDL_PushEvent(&quit);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Processor")) {
            if (ImGui::MenuItem("Cold Reset")) {
                Sys_Reset(0);
            }
            if (ImGui::MenuItem("Warm Reset")) {
                Sys_Reset(1);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Windows")) {
            if (ImGui::MenuItem("Tape 1", nullptr, g_platform.showTape[0])) {
                g_platform.showTape[0] = !g_platform.showTape[0];
            }
            if (ImGui::MenuItem("Tape 2", nullptr, g_platform.showTape[1])) {
                g_platform.showTape[1] = !g_platform.showTape[1];
            }
            if (ImGui::MenuItem("Debugger", nullptr, g_platform.showDebugger)) {
                g_platform.showDebugger = !g_platform.showDebugger;
            }
            if (ImGui::MenuItem("Options", nullptr, g_platform.showOptions)) {
                g_platform.showOptions = !g_platform.showOptions;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Options")) {
            if (ImGui::BeginMenu("CPU Speed")) {
                speed_t speed = Sys_Get8080Speed();
                if (ImGui::MenuItem("2.04 MHz", nullptr, speed == MHZ_2_04))
                    Sys_Set8080Speed(MHZ_2_04);
                if (ImGui::MenuItem("2.38 MHz", nullptr, speed == MHZ_2_38))
                    Sys_Set8080Speed(MHZ_2_38);
                if (ImGui::MenuItem("2.86 MHz", nullptr, speed == MHZ_2_86))
                    Sys_Set8080Speed(MHZ_2_86);
                if (ImGui::MenuItem("Unregulated", nullptr, speed == MHZ_unregulated))
                    Sys_Set8080Speed(MHZ_unregulated);
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Display Color")) {
                if (ImGui::MenuItem("White", nullptr, g_platform.displayColor == 0)) {
                    g_platform.displayColor = 0;
                    g_platform.screenDirty = true;
                }
                if (ImGui::MenuItem("Green", nullptr, g_platform.displayColor == 1)) {
                    g_platform.displayColor = 1;
                    g_platform.screenDirty = true;
                }
                if (ImGui::MenuItem("Amber", nullptr, g_platform.displayColor == 2)) {
                    g_platform.displayColor = 2;
                    g_platform.screenDirty = true;
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Character Set")) {
                if (ImGui::MenuItem("6574 (Standard)", nullptr, g_platform.activeCharset == 0)) {
                    g_platform.activeCharset = 0;
                    g_platform.screenDirty = true;
                }
                if (ImGui::MenuItem("6575 (Alternate)", nullptr, g_platform.activeCharset == 1)) {
                    g_platform.activeCharset = 1;
                    g_platform.screenDirty = true;
                }
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Key Mapping")) {
                // TODO: show key mapping help
            }
            if (ImGui::MenuItem("About")) {
                // TODO: about dialog
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }
}

// --- Core callbacks ---
extern "C" void UI_TimedNote(char *msg, int duration) {
    if (msg) {
        snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg), "%s", msg);
        g_platform.statusTimer = duration;
    }
}

extern "C" void UI_NoteSpeed(char *msg) {
    if (msg) {
        snprintf(g_platform.speedMsg, sizeof(g_platform.speedMsg), "%s", msg);
    }
}
