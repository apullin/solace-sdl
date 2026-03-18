// ui_tape.cpp -- ImGui-based virtual tape control windows for the SDL2 port.
// Implements transport controls, file operations, status display, and
// notification callbacks corresponding to the original Win32 wintape.c.

#include "platform.h"
#include <cstdio>
#include <cstring>

// =====================================================================
//  Notification event codes (must match the core's definitions in solace.c)
// =====================================================================
enum {
    WT_EOF       = 1,   // hit end of tape -- force stop
    WT_TIME      = 2,   // timestamp update, param = tenths of seconds
    WT_PLAYSTATE = 3,   // play, record, etc.
    WT_FILESTATE = 4    // changed to empty or whatever
};

// =====================================================================
//  Per-unit UI state -- mirrors what the core tells us via notifications
// =====================================================================
static struct TapeUiState {
    int  playstate;                // EMPTY / STOP / PLAY / FWD / REW / RECORD
    int  curtime;                  // current position in tenths of seconds
    char filename[1024];           // path of loaded tape file (empty = unnamed)
    bool dirty;                    // has tape been modified?

    // File browser instances -- one for Load, one for Save As
    FileBrowser fbLoad;
    FileBrowser fbSaveAs;

    // Inline filename input for the Save path when doing Save As from input
    char saveAsPath[1024];

    // Time set popup
    bool showTimePopup;
    char timeInputBuf[32];
} s_tape[2];

// =====================================================================
//  Helpers
// =====================================================================

// Return a human-readable name for the current play state.
static const char* PlaystateName(int ps) {
    switch (ps) {
        case EMPTY:  return "Empty";
        case STOP:   return "Stopped";
        case PLAY:   return "Playing";
        case FWD:    return "Fast Forward";
        case REW:    return "Rewind";
        case RECORD: return "Recording";
        default:     return "Unknown";
    }
}

// Query the play state from the core into our cached copy.
static void RefreshPlaystate(int unit) {
    Sys_GetTapeProp(unit, TPROP_PLAYSTATE, &s_tape[unit].playstate);
}

// Format tenths-of-seconds as MM:SS.T
static void FormatTime(int tenths, char* buf, int bufsz) {
    int totalSec = tenths / 10;
    int frac     = tenths % 10;
    int minutes  = totalSec / 60;
    int seconds  = totalSec % 60;
    snprintf(buf, bufsz, "%02d:%02d.%d", minutes, seconds, frac);
}

// =====================================================================
//  Render one tape unit window
// =====================================================================
static void RenderTapeUnit(int unit) {
    TapeUiState& ts = s_tape[unit];
    int ps = ts.playstate;

    // ---- Status section ----
    {
        // Tape loaded / empty indicator
        if (ps == EMPTY) {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "No tape loaded");
        } else {
            const char* fname = ts.filename;
            if (fname[0] == '\0') fname = "<unnamed>";
            ImGui::Text("Tape: %s", fname);
        }

        // Play state + motor
        ImGui::Text("State: %s", PlaystateName(ps));
        ImGui::SameLine();

        // Motor indicator
        int motorForce = 0;
        Sys_GetTapeProp(unit, TPROP_FORCEMOTOR, &motorForce);
        if (motorForce)
            ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "  [Motor Forced]");

        // Position display
        char timeBuf[32];
        FormatTime(ts.curtime, timeBuf, sizeof(timeBuf));
        ImGui::Text("Position: %s", timeBuf);

        // Dirty flag
        if (ps != EMPTY) {
            int dirtyVal = 0;
            Sys_GetTapeProp(unit, TPROP_DIRTY, &dirtyVal);
            ts.dirty = (dirtyVal != 0);
            if (ts.dirty) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), " [modified]");
            }
        }

        // Write-protect status
        if (ps != EMPTY) {
            int wp = 0;
            Sys_GetTapeProp(unit, TPROP_WRITEPROTECT, &wp);
            if (wp) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), " [write-protected]");
            }
        }
    }

    ImGui::Separator();

    // ---- Transport controls ----
    {
        bool tapePresent = (ps != EMPTY);
        bool isStopped   = (ps == STOP);
        bool isRecording = (ps == RECORD);

        // Record -- only from STOP, and only if not write-protected
        {
            int wp = 0;
            if (tapePresent) Sys_GetTapeProp(unit, TPROP_WRITEPROTECT, &wp);
            bool canRecord = tapePresent && isStopped && !wp;
            if (!canRecord) ImGui::BeginDisabled();
            if (ImGui::Button("Record")) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, RECORD);
            }
            if (!canRecord) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Stop -- available when not already stopped/empty
        {
            bool canStop = tapePresent && ps != STOP;
            if (!canStop) ImGui::BeginDisabled();
            if (ImGui::Button("Stop")) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, STOP);
            }
            if (!canStop) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Play -- only from STOP
        {
            bool canPlay = isStopped;
            if (!canPlay) ImGui::BeginDisabled();
            if (ImGui::Button("Play")) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, PLAY);
            }
            if (!canPlay) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Fast Forward -- not during RECORD and not already in FWD
        {
            bool canFwd = tapePresent && !isRecording && ps != FWD;
            if (!canFwd) ImGui::BeginDisabled();
            if (ImGui::Button("FF >>")) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, FWD);
            }
            if (!canFwd) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Rewind -- not during RECORD and not already in REW
        {
            bool canRew = tapePresent && !isRecording && ps != REW;
            if (!canRew) ImGui::BeginDisabled();
            if (ImGui::Button("<< Rew")) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, REW);
            }
            if (!canRew) ImGui::EndDisabled();
        }
    }

    ImGui::Separator();

    // ---- File operations ----
    {
        bool tapePresent = (ps != EMPTY);
        bool isStopped   = (ps == STOP);

        // New Tape -- allowed when EMPTY or STOP
        {
            bool canNew = (ps == EMPTY || isStopped);
            if (!canNew) ImGui::BeginDisabled();
            if (ImGui::Button("New Tape")) {
                // If a modified tape is present, warn (simple approach)
                bool proceed = true;
                if (tapePresent && ts.dirty) {
                    // For now, proceed anyway -- a full confirmation dialog
                    // could be added later.
                }
                if (proceed) {
                    ts.filename[0] = '\0';
                    Sys_TapeFile(unit, VTF_NewTape, nullptr);
                }
            }
            if (!canNew) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Load -- allowed when EMPTY or STOP
        {
            bool canLoad = (ps == EMPTY || isStopped);
            if (!canLoad) ImGui::BeginDisabled();
            if (ImGui::Button("Load...")) {
                // Determine a reasonable starting directory
                const char* startDir = nullptr;
                if (ts.filename[0] != '\0') {
                    // Use directory of the currently loaded file
                    static char dirBuf[1024];
                    strncpy(dirBuf, ts.filename, sizeof(dirBuf) - 1);
                    dirBuf[sizeof(dirBuf) - 1] = '\0';
                    char* sep = strrchr(dirBuf, '/');
                    if (sep) { *sep = '\0'; startDir = dirBuf; }
                }
                char titleBuf[64];
                snprintf(titleBuf, sizeof(titleBuf), "Load Tape (Unit %d)", unit + 1);
                FileBrowser_Open(&ts.fbLoad, titleBuf, startDir, "*.svt");
            }
            if (!canLoad) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Save -- allowed when tape present and has a filename
        {
            bool canSave = tapePresent && ts.filename[0] != '\0';
            if (!canSave) ImGui::BeginDisabled();
            if (ImGui::Button("Save")) {
                char pathBuf[1024];
                strncpy(pathBuf, ts.filename, sizeof(pathBuf) - 1);
                pathBuf[sizeof(pathBuf) - 1] = '\0';
                int stat = Sys_TapeFile(unit, VTF_SaveTape, pathBuf);
                if (stat != 0) {
                    // Error saving -- could show alert
                }
            }
            if (!canSave) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Save As -- allowed when tape is present
        {
            bool canSaveAs = tapePresent;
            if (!canSaveAs) ImGui::BeginDisabled();
            if (ImGui::Button("Save As...")) {
                const char* startDir = nullptr;
                if (ts.filename[0] != '\0') {
                    static char dirBuf[1024];
                    strncpy(dirBuf, ts.filename, sizeof(dirBuf) - 1);
                    dirBuf[sizeof(dirBuf) - 1] = '\0';
                    char* sep = strrchr(dirBuf, '/');
                    if (sep) { *sep = '\0'; startDir = dirBuf; }
                }
                char titleBuf[64];
                snprintf(titleBuf, sizeof(titleBuf), "Save Tape As (Unit %d)", unit + 1);
                FileBrowser_Open(&ts.fbSaveAs, titleBuf, startDir, "*.svt");
            }
            if (!canSaveAs) ImGui::EndDisabled();
        }

        ImGui::SameLine();

        // Eject -- only when stopped
        {
            bool canEject = isStopped;
            if (!canEject) ImGui::BeginDisabled();
            if (ImGui::Button("Eject")) {
                Sys_TapeFile(unit, VTF_EjectTape, nullptr);
                ts.filename[0] = '\0';
            }
            if (!canEject) ImGui::EndDisabled();
        }
    }

    ImGui::Separator();

    // ---- Tape options row ----
    {
        bool tapePresent = (ps != EMPTY);

        // Force-motor checkbox
        int motorForce = 0;
        Sys_GetTapeProp(unit, TPROP_FORCEMOTOR, &motorForce);
        bool motorBool = (motorForce != 0);
        if (ImGui::Checkbox("Force Motor", &motorBool)) {
            Sys_SetTapeProp(unit, TPROP_FORCEMOTOR, motorBool ? 1 : 0);
        }

        ImGui::SameLine();

        // Write-protect toggle
        if (!tapePresent) ImGui::BeginDisabled();
        int wp = 0;
        if (tapePresent) Sys_GetTapeProp(unit, TPROP_WRITEPROTECT, &wp);
        bool wpBool = (wp != 0);
        if (ImGui::Checkbox("Write Protect", &wpBool)) {
            Sys_SetTapeProp(unit, TPROP_WRITEPROTECT, wpBool ? 1 : 0);
            // If currently recording and we just enabled write-protect, stop
            if (wpBool && ps == RECORD) {
                Sys_SetTapeProp(unit, TPROP_PLAYSTATE, STOP);
            }
        }
        if (!tapePresent) ImGui::EndDisabled();

        ImGui::SameLine();

        // Set Time button
        if (!tapePresent) ImGui::BeginDisabled();
        if (ImGui::Button("Set Time...")) {
            ts.showTimePopup = true;
            FormatTime(ts.curtime, ts.timeInputBuf, sizeof(ts.timeInputBuf));
        }
        if (!tapePresent) ImGui::EndDisabled();
    }

    // ---- Set Time popup ----
    if (ts.showTimePopup) {
        char popupId[64];
        snprintf(popupId, sizeof(popupId), "Set Time##tape%d", unit);
        ImGui::OpenPopup(popupId);

        if (ImGui::BeginPopupModal(popupId, &ts.showTimePopup, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Enter tape position (seconds, e.g. 12.5):");
            ImGui::InputText("##timeinput", ts.timeInputBuf, sizeof(ts.timeInputBuf));

            if (ImGui::Button("OK", ImVec2(80, 0))) {
                float ftime = 0.0f;
                if (sscanf(ts.timeInputBuf, "%f", &ftime) == 1) {
                    int newtime = (int)(ftime * 10.0f);
                    if (newtime >= 0 && newtime < 30 * 60 * 10) {
                        Sys_SetTapeProp(unit, TPROP_POSITION, newtime);
                        // Re-read the actual position back
                        int actual = 0;
                        Sys_GetTapeProp(unit, TPROP_POSITION, &actual);
                        ts.curtime = actual;
                    }
                }
                ts.showTimePopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(80, 0))) {
                ts.showTimePopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // ---- File browser modals (rendered each frame while open) ----
    // Load browser
    FileBrowser_Render(&ts.fbLoad);
    if (ts.fbLoad.fileSelected) {
        ts.fbLoad.fileSelected = false;
        char pathBuf[1024];
        strncpy(pathBuf, ts.fbLoad.selectedFile, sizeof(pathBuf) - 1);
        pathBuf[sizeof(pathBuf) - 1] = '\0';
        int stat = Sys_TapeFile(unit, VTF_LoadTape, pathBuf);
        if (stat == 0) {
            strncpy(ts.filename, pathBuf, sizeof(ts.filename) - 1);
            ts.filename[sizeof(ts.filename) - 1] = '\0';
        }
    }

    // Save As browser
    FileBrowser_Render(&ts.fbSaveAs);
    if (ts.fbSaveAs.fileSelected) {
        ts.fbSaveAs.fileSelected = false;
        char pathBuf[1024];
        strncpy(pathBuf, ts.fbSaveAs.selectedFile, sizeof(pathBuf) - 1);
        pathBuf[sizeof(pathBuf) - 1] = '\0';
        int stat = Sys_TapeFile(unit, VTF_SaveTape, pathBuf);
        if (stat == 0) {
            strncpy(ts.filename, pathBuf, sizeof(ts.filename) - 1);
            ts.filename[sizeof(ts.filename) - 1] = '\0';
        }
    }
}

// =====================================================================
//  Public entry point -- called each frame from the main render loop
// =====================================================================
void Tape_Render() {
    for (int unit = 0; unit < 2; unit++) {
        if (!g_platform.showTape[unit]) continue;

        // Sync cached play state from the core each frame (cheap)
        RefreshPlaystate(unit);

        char title[32];
        snprintf(title, sizeof(title), "Tape %d", unit + 1);

        ImGui::SetNextWindowSize(ImVec2(480, 260), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(title, &g_platform.showTape[unit])) {
            RenderTapeUnit(unit);
        }
        ImGui::End();
    }
}

// =====================================================================
//  Notification callback -- called by the core (from C code)
// =====================================================================
extern "C" void UI_TapeNotify(int unit, int event, int param) {
    if (unit < 0 || unit > 1) return;

    TapeUiState& ts = s_tape[unit];

    switch (event) {

        case WT_EOF:
            // End-of-tape reached -- the core has already set STOP.
            // Refresh our cached play state.
            RefreshPlaystate(unit);
            break;

        case WT_TIME:
            // param is position in tenths of seconds
            ts.curtime = param;
            break;

        case WT_PLAYSTATE:
            // The play state changed (could be from the core, e.g. after
            // a tape file operation).  Refresh our copy.
            RefreshPlaystate(unit);
            break;

        case WT_FILESTATE:
            // A tape was loaded, created, or ejected.
            RefreshPlaystate(unit);
            break;

        default:
            break;
    }
}
