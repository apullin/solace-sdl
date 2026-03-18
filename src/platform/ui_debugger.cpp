// Solace 3.2 SDL2 Port -- Debugger Window (ImGui)
//
// Provides: register display with flags + change highlighting,
//           disassembly with breakpoint markers and click-to-toggle,
//           memory viewer with hex editing,
//           breakpoint list panel,
//           scrollable log window,
//           command input with history.

#include "platform.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <vector>
#include <string>

// ---------------------------------------------------------------------------
// Log buffer -- ring buffer of lines for the log panel
// ---------------------------------------------------------------------------
static const int LOG_MAX_LINES = 512;
static std::vector<std::string> g_logLines;
static bool g_logScrollToBottom = false;

// ---------------------------------------------------------------------------
// Command history
// ---------------------------------------------------------------------------
static const int CMD_HIST_MAX = 20;
static std::vector<std::string> g_cmdHistory;
static int g_cmdHistIdx = -1;    // -1 means "not browsing history"
static char g_cmdBuf[256] = {};

// ---------------------------------------------------------------------------
// Previous register values for change-highlight
// ---------------------------------------------------------------------------
static int g_prevRegs[14] = {};  // indexed by cpureg_t enum values
static bool g_prevRegsValid = false;

// ---------------------------------------------------------------------------
// Memory viewer state
// ---------------------------------------------------------------------------
static int g_memAddr = 0;
static char g_memAddrInput[8] = "0000";
static int g_memEditAddr = -1;      // address being edited (-1 = none)
static char g_memEditBuf[4] = {};

// ---------------------------------------------------------------------------
// Disassembly state
// ---------------------------------------------------------------------------
static int g_dasmStartAddr = -1;  // -1 means "follow PC"
static const int DASM_LINES = 32;

// ---------------------------------------------------------------------------
// Helper: append a line to the log
// ---------------------------------------------------------------------------
static void LogAppend(const char *str)
{
    if (!str) return;

    // Split on newlines so each line is separate
    const char *p = str;
    while (*p) {
        const char *nl = strchr(p, '\n');
        if (nl) {
            g_logLines.emplace_back(p, nl);
            p = nl + 1;
        } else {
            if (*p)
                g_logLines.emplace_back(p);
            break;
        }
    }

    // Trim old lines
    while ((int)g_logLines.size() > LOG_MAX_LINES)
        g_logLines.erase(g_logLines.begin());

    g_logScrollToBottom = true;
}

// ---------------------------------------------------------------------------
// Helper: check if an address has an opcode breakpoint (BRK_OP)
// ---------------------------------------------------------------------------
static int AddrHasBreakpoint(int addr)
{
    // Returns sernum > 0 if enabled bp, < 0 if disabled, 0 if none
    return check_brk((word)addr, BRK_OP);
}

// ---------------------------------------------------------------------------
// Helper: breakpoint type name
// ---------------------------------------------------------------------------
static const char *BrkTypeName(break_t t)
{
    switch (t) {
        case BRK_INVALID: return "???";
        case BRK_TEMP:    return "TEMP";
        case BRK_OP:      return "BPC";
        case BRK_IN:      return "BIN";
        case BRK_OUT:     return "BOUT";
        case BRK_RD:      return "BRB";
        case BRK_RD16:    return "BRW";
        case BRK_WR:      return "BWB";
        case BRK_WR16:    return "BWW";
        default:          return "???";
    }
}

// ---------------------------------------------------------------------------
// Helper: snapshot current registers for change detection
// ---------------------------------------------------------------------------
static void SnapshotRegisters()
{
    g_prevRegs[CPU_REG_A]  = CPU_RegRead(CPU_REG_A);
    g_prevRegs[CPU_REG_F]  = CPU_RegRead(CPU_REG_F);
    g_prevRegs[CPU_REG_B]  = CPU_RegRead(CPU_REG_B);
    g_prevRegs[CPU_REG_C]  = CPU_RegRead(CPU_REG_C);
    g_prevRegs[CPU_REG_D]  = CPU_RegRead(CPU_REG_D);
    g_prevRegs[CPU_REG_E]  = CPU_RegRead(CPU_REG_E);
    g_prevRegs[CPU_REG_H]  = CPU_RegRead(CPU_REG_H);
    g_prevRegs[CPU_REG_L]  = CPU_RegRead(CPU_REG_L);
    g_prevRegs[CPU_REG_AF] = CPU_RegRead(CPU_REG_AF);
    g_prevRegs[CPU_REG_BC] = CPU_RegRead(CPU_REG_BC);
    g_prevRegs[CPU_REG_DE] = CPU_RegRead(CPU_REG_DE);
    g_prevRegs[CPU_REG_HL] = CPU_RegRead(CPU_REG_HL);
    g_prevRegs[CPU_REG_PC] = CPU_RegRead(CPU_REG_PC);
    g_prevRegs[CPU_REG_SP] = CPU_RegRead(CPU_REG_SP);
    g_prevRegsValid = true;
}

// ---------------------------------------------------------------------------
// Helper: draw a register value, coloring red if changed since last step
// ---------------------------------------------------------------------------
static void DrawReg16(const char *label, cpureg_t reg)
{
    int val = CPU_RegRead(reg);
    bool changed = g_prevRegsValid && (val != g_prevRegs[(int)reg]);
    if (changed)
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
    ImGui::Text("%s: %04X (%d)", label, val & 0xFFFF, val & 0xFFFF);
    if (changed)
        ImGui::PopStyleColor();
}

static void DrawReg8(const char *label, cpureg_t reg)
{
    int val = CPU_RegRead(reg);
    bool changed = g_prevRegsValid && (val != g_prevRegs[(int)reg]);
    if (changed)
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
    ImGui::Text("%s: %02X (%d)", label, val & 0xFF, val & 0xFF);
    if (changed)
        ImGui::PopStyleColor();
}

// ---------------------------------------------------------------------------
// Helper: submit a command to the debugger interpreter
// ---------------------------------------------------------------------------
static void SubmitCommand(const char *cmd)
{
    char buf[256];
    strncpy(buf, cmd, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    // Log the command (bold-style -- prefix with "> ")
    char logLine[300];
    snprintf(logLine, sizeof(logLine), "> %s", buf);
    LogAppend(logLine);

    // Add to history (skip if duplicate of last entry)
    std::string s(buf);
    if (!s.empty()) {
        if (g_cmdHistory.empty() || g_cmdHistory.back() != s) {
            g_cmdHistory.push_back(s);
            if ((int)g_cmdHistory.size() > CMD_HIST_MAX)
                g_cmdHistory.erase(g_cmdHistory.begin());
        }
    }
    g_cmdHistIdx = -1;

    // Execute -- dbg_interp expects a mutable char*
    dbg_interp(buf);
}

// ---------------------------------------------------------------------------
// Callback for the command InputText (handles Up/Down history)
// ---------------------------------------------------------------------------
static int CmdInputCallback(ImGuiInputTextCallbackData *data)
{
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory) {
        if (g_cmdHistory.empty()) return 0;

        if (data->EventKey == ImGuiKey_UpArrow) {
            if (g_cmdHistIdx < 0)
                g_cmdHistIdx = (int)g_cmdHistory.size() - 1;
            else if (g_cmdHistIdx > 0)
                g_cmdHistIdx--;
        } else if (data->EventKey == ImGuiKey_DownArrow) {
            if (g_cmdHistIdx >= 0) {
                g_cmdHistIdx++;
                if (g_cmdHistIdx >= (int)g_cmdHistory.size())
                    g_cmdHistIdx = -1;
            }
        }

        if (g_cmdHistIdx >= 0 && g_cmdHistIdx < (int)g_cmdHistory.size()) {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, g_cmdHistory[g_cmdHistIdx].c_str());
        } else {
            data->DeleteChars(0, data->BufTextLen);
        }
    }
    return 0;
}

// ===================================================================
// Main debugger render
// ===================================================================
void Debugger_Render()
{
    if (!g_platform.showDebugger) return;

    ImGui::SetNextWindowSize(ImVec2(820, 700), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Debugger", &g_platform.showDebugger, ImGuiWindowFlags_NoScrollbar)) {
        ImGui::End();
        return;
    }

    bool isRunning = Sys_IsProgramRunning() != 0;

    // ---------------------------------------------------------------
    // Toolbar
    // ---------------------------------------------------------------
    {
        if (isRunning) {
            ImGui::BeginDisabled();
            ImGui::Button("Run (F5)");
            ImGui::EndDisabled();
        } else {
            if (ImGui::Button("Run (F5)")) {
                SnapshotRegisters();
                Sys_DbgNotify(RUN_KEY, 0);
            }
        }

        ImGui::SameLine();
        if (isRunning) {
            ImGui::BeginDisabled();
            ImGui::Button("Step Over (F6)");
            ImGui::EndDisabled();
        } else {
            if (ImGui::Button("Step Over (F6)")) {
                SnapshotRegisters();
                Sys_DbgNotify(STEP_KEY, 1);
            }
        }

        ImGui::SameLine();
        if (isRunning) {
            ImGui::BeginDisabled();
            ImGui::Button("Step Into (F7)");
            ImGui::EndDisabled();
        } else {
            if (ImGui::Button("Step Into (F7)")) {
                SnapshotRegisters();
                Sys_DbgNotify(STEPI_KEY, 1);
            }
        }

        ImGui::SameLine();
        if (!isRunning) {
            ImGui::BeginDisabled();
            ImGui::Button("Break");
            ImGui::EndDisabled();
        } else {
            if (ImGui::Button("Break")) {
                Sys_DbgNotify(DEBUG_KEY, 0);
            }
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (isRunning)
            ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.3f, 1.0f), "RUNNING");
        else
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.3f, 1.0f), "HALTED");
    }

    ImGui::Separator();

    // ---------------------------------------------------------------
    // Main area: left column (registers + breakpoints), right column (disasm)
    // Reserve space at the bottom for log + command input
    // ---------------------------------------------------------------
    float bottomReserve = 220.0f; // log + command
    float availH = ImGui::GetContentRegionAvail().y - bottomReserve;
    if (availH < 100.0f) availH = 100.0f;

    // Top section: registers/breakpoints on left, disassembly on right
    ImGui::BeginChild("TopSection", ImVec2(0, availH), false);
    {
        float leftW = 260.0f;

        // Left column
        ImGui::BeginChild("LeftCol", ImVec2(leftW, 0), false);
        {
            // === Registers Panel ===
            if (ImGui::CollapsingHeader("Registers", ImGuiTreeNodeFlags_DefaultOpen)) {

                DrawReg16("PC", CPU_REG_PC);
                DrawReg16("SP", CPU_REG_SP);
                ImGui::Separator();
                DrawReg16("AF", CPU_REG_AF);
                DrawReg16("BC", CPU_REG_BC);
                DrawReg16("DE", CPU_REG_DE);
                DrawReg16("HL", CPU_REG_HL);
                ImGui::Separator();

                // Individual 8-bit registers
                DrawReg8(" A", CPU_REG_A);
                ImGui::SameLine(130);
                DrawReg8("F", CPU_REG_F);

                DrawReg8(" B", CPU_REG_B);
                ImGui::SameLine(130);
                DrawReg8("C", CPU_REG_C);

                DrawReg8(" D", CPU_REG_D);
                ImGui::SameLine(130);
                DrawReg8("E", CPU_REG_E);

                DrawReg8(" H", CPU_REG_H);
                ImGui::SameLine(130);
                DrawReg8("L", CPU_REG_L);

                // Flags decoded
                ImGui::Separator();
                int f = CPU_RegRead(CPU_REG_F);
                bool fChanged = g_prevRegsValid && (f != g_prevRegs[CPU_REG_F]);
                if (fChanged)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));

                ImGui::Text("Flags: %c%c%c%c%c%c",
                    (f & 0x80) ? 'S' : '-',   // S_FLAG
                    (f & 0x40) ? 'Z' : '-',   // Z_FLAG
                    (f & 0x10) ? 'H' : '-',   // H_FLAG
                    (f & 0x04) ? 'P' : '-',   // P_FLAG
                    (f & 0x02) ? 'N' : '-',   // N_FLAG
                    (f & 0x01) ? 'C' : '-');   // C_FLAG

                if (fChanged)
                    ImGui::PopStyleColor();
            }

            ImGui::Spacing();

            // === Breakpoints Panel ===
            if (ImGui::CollapsingHeader("Breakpoints", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (breaknum <= 1) {
                    ImGui::TextDisabled("  (no breakpoints)");
                } else {
                    // Header
                    ImGui::Columns(4, "bpCols", true);
                    ImGui::SetColumnWidth(0, 30);
                    ImGui::SetColumnWidth(1, 50);
                    ImGui::SetColumnWidth(2, 60);
                    ImGui::SetColumnWidth(3, 100);
                    ImGui::Text("#");  ImGui::NextColumn();
                    ImGui::Text("Type"); ImGui::NextColumn();
                    ImGui::Text("Addr"); ImGui::NextColumn();
                    ImGui::Text("State"); ImGui::NextColumn();
                    ImGui::Separator();

                    for (int i = 1; i < breaknum; i++) {
                        breakpoint_t &bp = breakpoints[i];
                        if (bp.btype == BRK_INVALID) continue;

                        ImGui::PushID(i);

                        // Serial number
                        ImGui::Text("%d", bp.sernum);
                        ImGui::NextColumn();

                        // Type
                        ImGui::Text("%s", BrkTypeName(bp.btype));
                        ImGui::NextColumn();

                        // Address
                        ImGui::Text("%04X", bp.addr & 0xFFFF);
                        ImGui::NextColumn();

                        // Enable/disable toggle + delete
                        if (bp.enabled) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.3f, 1.0f, 0.3f, 1.0f));
                            ImGui::Text("ON ");
                            ImGui::PopStyleColor();
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
                            ImGui::Text("OFF");
                            ImGui::PopStyleColor();
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton(bp.enabled ? "Dis" : "En")) {
                            char cmd[32];
                            snprintf(cmd, sizeof(cmd), "%s #%d",
                                     bp.enabled ? "bd" : "be", bp.sernum);
                            SubmitCommand(cmd);
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("X")) {
                            char cmd[32];
                            snprintf(cmd, sizeof(cmd), "bk #%d", bp.sernum);
                            SubmitCommand(cmd);
                        }
                        ImGui::NextColumn();

                        ImGui::PopID();
                    }
                    ImGui::Columns(1);
                }

                ImGui::Spacing();
            }
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // Right column: Disassembly
        ImGui::BeginChild("RightCol", ImVec2(0, 0), false);
        {
            if (ImGui::CollapsingHeader("Disassembly", ImGuiTreeNodeFlags_DefaultOpen)) {
                int pc = CPU_RegRead(CPU_REG_PC);

                // Always start from PC for now; scroll keeps PC visible
                int startAddr = (g_dasmStartAddr < 0) ? pc : g_dasmStartAddr;

                // If PC is way outside our current view, reset to follow
                if (g_dasmStartAddr >= 0) {
                    // Check if PC is within our visible range
                    int testAddr = g_dasmStartAddr;
                    bool pcVisible = false;
                    for (int i = 0; i < DASM_LINES; i++) {
                        if (testAddr == pc) { pcVisible = true; break; }
                        char tmpBuf[128];
                        int len = DAsm(tmpBuf, (word)testAddr, 0);
                        if (len <= 0) len = 1;
                        testAddr = (testAddr + len) & 0xFFFF;
                    }
                    if (!pcVisible) {
                        g_dasmStartAddr = -1;
                        startAddr = pc;
                    }
                }

                ImGui::BeginChild("DasmScroll", ImVec2(0, 0), true,
                    ImGuiWindowFlags_HorizontalScrollbar);
                {
                    int addr = startAddr;
                    for (int i = 0; i < DASM_LINES; i++) {
                        char dasmBuf[128];
                        int len = DAsm(dasmBuf, (word)addr, 0);
                        if (len <= 0) len = 1;

                        // Check for breakpoint at this address
                        int bpState = AddrHasBreakpoint(addr);

                        ImGui::PushID(addr + i * 0x10000);

                        // Breakpoint marker column
                        if (bpState > 0) {
                            // Active breakpoint -- red circle
                            ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "@");
                        } else if (bpState < 0) {
                            // Disabled breakpoint -- dim circle
                            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.0f, 1.0f), "o");
                        } else {
                            ImGui::TextDisabled(" ");
                        }

                        ImGui::SameLine();

                        // PC indicator
                        bool isPC = (addr == pc);

                        // Full line -- clickable to toggle breakpoint
                        char lineText[160];
                        snprintf(lineText, sizeof(lineText), "%s %04X: %s",
                                 isPC ? ">>" : "  ", addr & 0xFFFF, dasmBuf);

                        if (isPC) {
                            ImGui::PushStyleColor(ImGuiCol_Text,
                                ImVec4(1.0f, 1.0f, 0.0f, 1.0f));
                        }

                        // Make entire line selectable for click-to-toggle-breakpoint
                        if (ImGui::Selectable(lineText, isPC, ImGuiSelectableFlags_AllowDoubleClick)) {
                            if (ImGui::IsMouseDoubleClicked(0)) {
                                // Double-click: toggle breakpoint
                                if (bpState > 0 || bpState < 0) {
                                    // Has breakpoint -- kill it
                                    char cmd[32];
                                    snprintf(cmd, sizeof(cmd), "bk #%d",
                                             bpState > 0 ? bpState : -bpState);
                                    SubmitCommand(cmd);
                                } else {
                                    // No breakpoint -- add one
                                    char cmd[32];
                                    snprintf(cmd, sizeof(cmd), "bp %04X", addr & 0xFFFF);
                                    SubmitCommand(cmd);
                                }
                            }
                        }

                        if (isPC)
                            ImGui::PopStyleColor();

                        ImGui::PopID();

                        addr = (addr + len) & 0xFFFF;
                    }
                }
                ImGui::EndChild();
            }
        }
        ImGui::EndChild();
    }
    ImGui::EndChild();

    ImGui::Separator();

    // ---------------------------------------------------------------
    // Bottom area: Memory viewer | Log + Command input
    // ---------------------------------------------------------------
    ImGui::BeginChild("BottomSection", ImVec2(0, 0), false);
    {
        float memPanelW = 530.0f;
        float totalW = ImGui::GetContentRegionAvail().x;
        if (memPanelW > totalW * 0.6f) memPanelW = totalW * 0.6f;

        // Memory viewer on left side of bottom
        ImGui::BeginChild("MemPanel", ImVec2(memPanelW, 0), false);
        {
            if (ImGui::CollapsingHeader("Memory", ImGuiTreeNodeFlags_DefaultOpen)) {
                // Address input
                ImGui::SetNextItemWidth(70);
                if (ImGui::InputText("Addr##memaddr", g_memAddrInput,
                        sizeof(g_memAddrInput),
                        ImGuiInputTextFlags_CharsHexadecimal |
                        ImGuiInputTextFlags_EnterReturnsTrue)) {
                    unsigned int parsed = 0;
                    if (sscanf(g_memAddrInput, "%x", &parsed) == 1) {
                        g_memAddr = parsed & 0xFFFF;
                    }
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("-16")) {
                    g_memAddr = (g_memAddr - 0x10) & 0xFFFF;
                    snprintf(g_memAddrInput, sizeof(g_memAddrInput), "%04X", g_memAddr);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("+16")) {
                    g_memAddr = (g_memAddr + 0x10) & 0xFFFF;
                    snprintf(g_memAddrInput, sizeof(g_memAddrInput), "%04X", g_memAddr);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Go SP")) {
                    g_memAddr = CPU_RegRead(CPU_REG_SP) & 0xFFFF;
                    snprintf(g_memAddrInput, sizeof(g_memAddrInput), "%04X", g_memAddr);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Go PC")) {
                    g_memAddr = CPU_RegRead(CPU_REG_PC) & 0xFFFF;
                    snprintf(g_memAddrInput, sizeof(g_memAddrInput), "%04X", g_memAddr);
                }

                ImGui::BeginChild("MemGrid", ImVec2(0, 0), true,
                    ImGuiWindowFlags_HorizontalScrollbar);
                {
                    // Header row
                    ImGui::TextDisabled("       00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F   ASCII");
                    ImGui::Separator();

                    for (int row = 0; row < 16; row++) {
                        int rowAddr = (g_memAddr + row * 16) & 0xFFFF;

                        // Address
                        ImGui::Text("%04X: ", rowAddr);

                        // Hex bytes
                        for (int col = 0; col < 16; col++) {
                            ImGui::SameLine();
                            int byteAddr = (rowAddr + col) & 0xFFFF;
                            byte b = Sys_ReadMappedByte((word)byteAddr);

                            if (g_memEditAddr == byteAddr) {
                                // Currently editing this byte
                                ImGui::SetNextItemWidth(22);
                                ImGui::PushID(byteAddr);
                                ImGuiInputTextFlags editFlags =
                                    ImGuiInputTextFlags_CharsHexadecimal |
                                    ImGuiInputTextFlags_EnterReturnsTrue |
                                    ImGuiInputTextFlags_AutoSelectAll;
                                if (ImGui::InputText("##edit", g_memEditBuf,
                                        sizeof(g_memEditBuf), editFlags)) {
                                    // Enter pressed -- write the byte
                                    unsigned int newVal = 0;
                                    if (sscanf(g_memEditBuf, "%x", &newVal) == 1) {
                                        Sys_WriteMappedByte((word)byteAddr,
                                            (byte)(newVal & 0xFF));
                                    }
                                    g_memEditAddr = -1;
                                }
                                // If we clicked away, cancel edit
                                if (!ImGui::IsItemActive() && g_memEditAddr == byteAddr) {
                                    // Keep editing until Enter or Escape
                                    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                                        g_memEditAddr = -1;
                                    }
                                }
                                ImGui::PopID();
                            } else {
                                // Normal display -- clickable
                                char hexStr[4];
                                snprintf(hexStr, sizeof(hexStr), "%02X", b);
                                ImGui::PushID(byteAddr);
                                if (ImGui::Selectable(hexStr, false,
                                        ImGuiSelectableFlags_None,
                                        ImVec2(22, 0))) {
                                    g_memEditAddr = byteAddr;
                                    snprintf(g_memEditBuf, sizeof(g_memEditBuf),
                                        "%02X", b);
                                }
                                ImGui::PopID();
                            }
                        }

                        // ASCII column
                        ImGui::SameLine();
                        ImGui::TextDisabled(" ");
                        ImGui::SameLine();
                        char ascii[20] = {};
                        for (int col = 0; col < 16; col++) {
                            byte b = Sys_ReadMappedByte(
                                (word)((rowAddr + col) & 0xFFFF));
                            ascii[col] = (b >= 0x20 && b < 0x7F) ? (char)b : '.';
                        }
                        ascii[16] = '\0';
                        ImGui::Text("%s", ascii);
                    }
                }
                ImGui::EndChild();
            }
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // Log + Command input on right side of bottom
        ImGui::BeginChild("LogCmdPanel", ImVec2(0, 0), false);
        {
            // Log window
            if (ImGui::CollapsingHeader("Log", ImGuiTreeNodeFlags_DefaultOpen)) {
                float logH = ImGui::GetContentRegionAvail().y - 30.0f;
                if (logH < 50.0f) logH = 50.0f;

                ImGui::BeginChild("LogScroll", ImVec2(0, logH), true);
                {
                    ImGuiListClipper clipper;
                    clipper.Begin((int)g_logLines.size());
                    while (clipper.Step()) {
                        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
                            // Bold style for command lines (start with "> ")
                            if (g_logLines[i].size() >= 2 &&
                                g_logLines[i][0] == '>' &&
                                g_logLines[i][1] == ' ')
                            {
                                ImGui::PushStyleColor(ImGuiCol_Text,
                                    ImVec4(0.6f, 0.8f, 1.0f, 1.0f));
                                ImGui::TextUnformatted(g_logLines[i].c_str());
                                ImGui::PopStyleColor();
                            } else {
                                ImGui::TextUnformatted(g_logLines[i].c_str());
                            }
                        }
                    }
                    clipper.End();

                    if (g_logScrollToBottom) {
                        ImGui::SetScrollHereY(1.0f);
                        g_logScrollToBottom = false;
                    }
                }
                ImGui::EndChild();
            }

            // Command input
            ImGui::SetNextItemWidth(-1);
            ImGuiInputTextFlags cmdFlags =
                ImGuiInputTextFlags_EnterReturnsTrue |
                ImGuiInputTextFlags_CallbackHistory;
            if (ImGui::InputText("##cmdinput", g_cmdBuf, sizeof(g_cmdBuf),
                    cmdFlags, CmdInputCallback)) {
                if (g_cmdBuf[0] != '\0') {
                    SubmitCommand(g_cmdBuf);
                } else {
                    // Empty enter: repeat last command (like the original)
                    if (!g_cmdHistory.empty()) {
                        SubmitCommand(g_cmdHistory.back().c_str());
                    }
                }
                g_cmdBuf[0] = '\0';
                // Keep focus on input
                ImGui::SetKeyboardFocusHere(-1);
            }

            // If just opened the debugger, focus the command input
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere(-1);
            }
        }
        ImGui::EndChild();
    }
    ImGui::EndChild();

    ImGui::End();
}

// ===================================================================
// Core callbacks
// ===================================================================

extern "C" void UI_DbgWinLog(char *str, int bold)
{
    (void)bold;
    LogAppend(str);
}

extern "C" int UI_DbgWinActive(void)
{
    return g_platform.showDebugger ? 1 : 0;
}

extern "C" void UI_DbgWin(DbgWinMsg_t msg, int arg)
{
    switch (msg) {
        case DW_Activate:
            g_platform.showDebugger = true;
            SnapshotRegisters();
            break;
        case DW_ActivateStep:
            g_platform.showDebugger = true;
            // Registers already snapshotted before the step was issued
            break;
        case DW_Inactivate:
            // CPU is running; keep window open but note state
            break;
        case DW_Close:
            g_platform.showDebugger = false;
            break;
        case DW_Update:
            // The ImGui window re-reads state every frame,
            // so we just need to ensure dirty flags propagate.
            // Reset disasm follow if update requests HOME_DASM
            if (arg & HOME_DASM) {
                g_dasmStartAddr = -1;
            }
            break;
        default:
            break;
    }
}
