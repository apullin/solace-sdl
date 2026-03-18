#include "platform.h"
#include <cstdio>
#include <cstring>

static char logBuffer[4096] = {};
static int logLen = 0;

void Debugger_Render() {
    if (!g_platform.showDebugger) return;

    ImGui::SetNextWindowSize(ImVec2(600, 500), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Debugger", &g_platform.showDebugger)) {
        // Toolbar buttons
        if (ImGui::Button("Run")) Sys_DbgNotify(RUN_KEY, 0);
        ImGui::SameLine();
        if (ImGui::Button("Step Over")) Sys_DbgNotify(STEP_KEY, 1);
        ImGui::SameLine();
        if (ImGui::Button("Step Into")) Sys_DbgNotify(STEPI_KEY, 1);
        ImGui::SameLine();
        if (ImGui::Button("Break")) Sys_DbgNotify(DEBUG_KEY, 0);

        ImGui::Separator();

        // Registers
        if (ImGui::CollapsingHeader("Registers", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Columns(4, "regs", false);
            ImGui::Text("PC: %04X", CPU_RegRead(CPU_REG_PC));
            ImGui::NextColumn();
            ImGui::Text("SP: %04X", CPU_RegRead(CPU_REG_SP));
            ImGui::NextColumn();
            ImGui::Text("AF: %04X", CPU_RegRead(CPU_REG_AF));
            ImGui::NextColumn();
            ImGui::Text("BC: %04X", CPU_RegRead(CPU_REG_BC));
            ImGui::NextColumn();
            ImGui::Text("DE: %04X", CPU_RegRead(CPU_REG_DE));
            ImGui::NextColumn();
            ImGui::Text("HL: %04X", CPU_RegRead(CPU_REG_HL));
            ImGui::Columns(1);
        }

        // Disassembly
        if (ImGui::CollapsingHeader("Disassembly", ImGuiTreeNodeFlags_DefaultOpen)) {
            int pc = CPU_RegRead(CPU_REG_PC);
            int addr = pc;
            for (int i = 0; i < 20; i++) {
                char buf[128];
                int len = DAsm(buf, (word)addr, 0);

                // Highlight current PC
                if (addr == pc) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 0.0f, 1.0f));
                    ImGui::Text("-> %04X: %s", addr, buf);
                    ImGui::PopStyleColor();
                } else {
                    ImGui::Text("   %04X: %s", addr, buf);
                }
                addr += len;
            }
        }

        // Memory viewer (basic)
        if (ImGui::CollapsingHeader("Memory")) {
            static int memAddr = 0;
            ImGui::InputInt("Address", &memAddr, 16, 256);
            memAddr &= 0xFFFF;

            for (int row = 0; row < 8; row++) {
                int rowAddr = (memAddr + row * 16) & 0xFFFF;
                ImGui::Text("%04X:", rowAddr);
                ImGui::SameLine();
                char hex[64] = {};
                char ascii[20] = {};
                for (int col = 0; col < 16; col++) {
                    byte b = Sys_ReadMappedByte((word)((rowAddr + col) & 0xFFFF));
                    snprintf(hex + col * 3, 4, "%02X ", b);
                    ascii[col] = (b >= 0x20 && b < 0x7F) ? (char)b : '.';
                }
                ascii[16] = '\0';
                ImGui::SameLine();
                ImGui::Text("%s %s", hex, ascii);
            }
        }

        // Log
        if (ImGui::CollapsingHeader("Log", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginChild("LogScroll", ImVec2(0, 100), true);
            ImGui::TextUnformatted(logBuffer);
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

// --- Core callbacks ---
extern "C" void UI_DbgWinLog(char *str, int bold) {
    (void)bold;
    if (!str) return;
    int slen = (int)strlen(str);
    if (logLen + slen + 1 < (int)sizeof(logBuffer)) {
        strcat(logBuffer + logLen, str);
        logLen += slen;
    }
}

extern "C" int UI_DbgWinActive(void) {
    return g_platform.showDebugger ? 1 : 0;
}

extern "C" void UI_DbgWin(DbgWinMsg_t msg, int arg) {
    (void)arg;
    switch (msg) {
        case DW_Activate:
            // Only show if user already opened it (don't auto-pop on boot)
            break;
        case DW_ActivateStep:
            g_platform.showDebugger = true;
            break;
        case DW_Close:
            g_platform.showDebugger = false;
            break;
        default:
            break;
    }
}
