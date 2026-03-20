#include "platform.h"
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <sys/stat.h>

extern "C" {
#include "hexfile.h"
}

// File browser instances for different dialog types
enum FileBrowserType {
    FB_NONE = 0,
    FB_LOAD_PROGRAM,
    FB_LOAD_ROM,
    FB_RUN_SCRIPT
};

static FileBrowser s_fileBrowser;
static FileBrowserType s_activeBrowser = FB_NONE;
static int s_snapshotCounter = 0;

// Help dialog state
static bool s_showAbout = false;
static bool s_showKeyMapping = false;

// Find the default start directory for a given file type.
// Looks for known subdirectories relative to the executable, falls back to cwd.
static const char* GetDefaultDir(const char* subdir) {
    static char buf[1024];

    // Try relative to cwd
    if (getcwd(buf, sizeof(buf))) {
        size_t len = strlen(buf);
        snprintf(buf + len, sizeof(buf) - len, "/%s", subdir);
        struct stat st;
        if (stat(buf, &st) == 0 && S_ISDIR(st.st_mode)) {
            return buf;
        }
        // Fall back to cwd
        buf[len] = '\0';
        return buf;
    }
    return ".";
}

// Save a BMP screenshot of the current Sol-20 display
static void CreateSnapshot() {
    // Find next available snapshot filename
    char filename[256];
    do {
        snprintf(filename, sizeof(filename), "snap%04d.bmp", s_snapshotCounter);
        s_snapshotCounter++;
    } while (access(filename, F_OK) == 0 && s_snapshotCounter < 10000);

    // Create an SDL_Surface from the screen pixels
    SDL_Surface* surface = SDL_CreateRGBSurfaceFrom(
        g_platform.screenPixels,
        SOL_COLS * CHAR_WIDTH,
        SOL_ROWS * CHAR_HEIGHT,
        32,                                      // bits per pixel
        SOL_COLS * CHAR_WIDTH * 4,               // pitch (bytes per row)
        0x00FF0000,                              // Rmask
        0x0000FF00,                              // Gmask
        0x000000FF,                              // Bmask
        0xFF000000                               // Amask
    );

    if (surface) {
        if (SDL_SaveBMP(surface, filename) == 0) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Saved snapshot: %s", filename);
            snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg), "%s", msg);
            g_platform.statusTimer = 60;
        } else {
            snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                     "Snapshot failed: %s", SDL_GetError());
            g_platform.statusTimer = 120;
        }
        SDL_FreeSurface(surface);
    }
}

// Handle the result of a completed file browser selection.
static void HandleFileSelection() {
    if (!s_fileBrowser.fileSelected) {
        s_activeBrowser = FB_NONE;
        // Release ImGui keyboard focus so emulator gets keys again
        ImGui::SetWindowFocus(nullptr);
        return;
    }

    char* path = s_fileBrowser.selectedFile;

    switch (s_activeBrowser) {
    case FB_LOAD_PROGRAM:
        {
            int stat = hexfile_read(path, 1, memimage);
            if (stat == HFILE_OK) {
                UI_InvalidateScreen();
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "Loaded: %s", path);
                g_platform.statusTimer = 60;
            }
        }
        break;

    case FB_LOAD_ROM:
        {
            int stat = hexfile_read(path, 0, memimage);
            if (stat == HFILE_OK) {
                // After loading a new ROM, cold-reset the machine
                Sys_Reset(0);
                Sys_LoadDefaultROM();  // in case the load overwrites default areas
                // Re-read the ROM file after reset (reset clears memory)
                hexfile_read(path, 0, memimage);
                UI_InvalidateScreen();
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "ROM loaded, cold reset: %s", path);
                g_platform.statusTimer = 60;
            } else {
                UI_Alert((char*)"The personality ROM image couldn't be loaded.\n"
                         "Using the built-in standard SOLOS ROM.");
                Sys_Reset(0);
                Sys_LoadDefaultROM();
                UI_InvalidateScreen();
            }
        }
        break;

    case FB_RUN_SCRIPT:
        {
            int rv = Sys_Script(path);
            if (rv >= 0) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "Running script: %s", path);
                g_platform.statusTimer = 60;
            } else {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "Failed to open script: %s", path);
                g_platform.statusTimer = 120;
            }
        }
        break;

    default:
        break;
    }

    s_activeBrowser = FB_NONE;
    // Release ImGui keyboard focus so emulator gets keys again
    ImGui::SetWindowFocus(nullptr);
}

void Toolbar_Render() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Load Program...")) {
                FileBrowser_Open(&s_fileBrowser, "Load Program",
                                 GetDefaultDir("binaries"),
                                 "*.ent;*.hex");
                s_activeBrowser = FB_LOAD_PROGRAM;
            }
            if (ImGui::MenuItem("Load ROM...")) {
                FileBrowser_Open(&s_fileBrowser, "Load ROM",
                                 GetDefaultDir("ROMs"),
                                 "*.rom;*.hex");
                s_activeBrowser = FB_LOAD_ROM;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Disk Factory...")) {
                g_platform.showDisk = true;
            }
            if (ImGui::MenuItem("Run Script...")) {
                FileBrowser_Open(&s_fileBrowser, "Run Script",
                                 GetDefaultDir("scripts"),
                                 "*.scr;*.txt;*.ent");
                s_activeBrowser = FB_RUN_SCRIPT;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Snapshot")) {
                CreateSnapshot();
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
                Sys_LoadDefaultROM();
                UI_InvalidateScreen();
                Sys_DbgNotify(FORCERUN_KEY, 0);
            }
            if (ImGui::MenuItem("Warm Reset")) {
                Sys_Reset(1);
                Sys_LoadDefaultROM();
                UI_InvalidateScreen();
                Sys_DbgNotify(FORCERUN_KEY, 0);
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

            if (ImGui::BeginMenu("Pixel Aspect")) {
                if (ImGui::MenuItem("1:1 (Square Pixels)", nullptr, g_platform.aspectMode == 0))
                    g_platform.aspectMode = 0;
                if (ImGui::MenuItem("4:3 CRT", nullptr, g_platform.aspectMode == 1))
                    g_platform.aspectMode = 1;
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Save Options")) {
                Settings_Save();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Key Mapping...")) {
                s_showKeyMapping = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Options...")) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "See html/solace_options.html for options documentation.");
                g_platform.statusTimer = 120;
            }
            if (ImGui::MenuItem("Debugger...")) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "See html/solace_dbg.html for debugger documentation.");
                g_platform.statusTimer = 120;
            }
            if (ImGui::MenuItem("Virtual Tapes...")) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "See html/solace_tape.html for virtual tape documentation.");
                g_platform.statusTimer = 120;
            }
            if (ImGui::MenuItem("N* Disk System...")) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "See html/solace_vdiskns.html for Northstar disk documentation.");
                g_platform.statusTimer = 120;
            }
            if (ImGui::MenuItem("CP/M...")) {
                snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                         "See html/solace_cpm.html for CP/M documentation.");
                g_platform.statusTimer = 120;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("About...")) {
                s_showAbout = true;
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

    // --- About dialog ---
    if (s_showAbout) {
        ImGui::OpenPopup("About Solace");
        s_showAbout = false;
    }
    if (ImGui::BeginPopupModal("About Solace", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Solace 3.2 -- SOL-20 Emulator");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("Sol Anachronistic Computer Emulation");
        ImGui::Spacing();
        ImGui::Text("Original by Jim Battle, 2000-2005");
        ImGui::Text("Slash & Burn Software");
        ImGui::Spacing();
        ImGui::Text("SDL2/ImGui port, 2026");
        ImGui::Spacing();
        ImGui::Text("Z80 emulation code (c) Marat Fayzullin");
        ImGui::Text("1994-1997");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("Freeware -- attribution requested");
        ImGui::Spacing();
        float buttonWidth = 120.0f;
        float windowWidth = ImGui::GetWindowSize().x;
        ImGui::SetCursorPosX((windowWidth - buttonWidth) * 0.5f);
        if (ImGui::Button("OK", ImVec2(buttonWidth, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // --- Key Mapping dialog ---
    if (s_showKeyMapping) {
        ImGui::OpenPopup("Key Mapping");
        s_showKeyMapping = false;
    }
    if (ImGui::BeginPopupModal("Key Mapping", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("The PC keyboard maps to the Sol keyboard, with");
        ImGui::Text("a few exceptions. The Sol has some keys that are");
        ImGui::Text("mapped to PC function keys as follows:");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::Text("Sol-20 Special Keys:");
        ImGui::Spacing();
        if (ImGui::BeginTable("##keymapping", 2, ImGuiTableFlags_None)) {
            ImGui::TableSetupColumn("PC Key", ImGuiTableColumnFlags_WidthFixed, 120.0f);
            ImGui::TableSetupColumn("Sol Function", ImGuiTableColumnFlags_WidthFixed, 250.0f);

            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F1");
                ImGui::TableNextColumn(); ImGui::Text("REPEAT (typematic)");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F2");
                ImGui::TableNextColumn(); ImGui::Text("MODE SELECT");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F3");
                ImGui::TableNextColumn(); ImGui::Text("CLEAR SCREEN");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F4");
                ImGui::TableNextColumn(); ImGui::Text("LOAD");

            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text(" ");
                ImGui::TableNextColumn(); ImGui::Text(" ");

            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F5");
                ImGui::TableNextColumn(); ImGui::Text("Debugger halt/run toggle");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F6");
                ImGui::TableNextColumn(); ImGui::Text("Debugger step over");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("F7");
                ImGui::TableNextColumn(); ImGui::Text("Debugger step into");

            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text(" ");
                ImGui::TableNextColumn(); ImGui::Text(" ");

            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("ESC");
                ImGui::TableNextColumn(); ImGui::Text("BREAK");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("HOME");
                ImGui::TableNextColumn(); ImGui::Text("HOME");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("Arrow keys");
                ImGui::TableNextColumn(); ImGui::Text("Cursor movement");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("DELETE");
                ImGui::TableNextColumn(); ImGui::Text("DEL (Shift+DEL = underscore)");
            ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Text("Ctrl+letter");
                ImGui::TableNextColumn(); ImGui::Text("Control codes (Ctrl+A = 0x01, etc.)");

            ImGui::EndTable();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("Like the Sol, there is no typematic repeat unless the "
                           "REPEAT key (F1) is held down.");
        ImGui::Spacing();
        ImGui::TextWrapped("CAPS LOCK + F1 resets the machine.");
        ImGui::Spacing();
        float buttonWidth = 120.0f;
        float windowWidth = ImGui::GetWindowSize().x;
        ImGui::SetCursorPosX((windowWidth - buttonWidth) * 0.5f);
        if (ImGui::Button("OK", ImVec2(buttonWidth, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Render the file browser if it is open
    if (s_fileBrowser.isOpen) {
        FileBrowser_Render(&s_fileBrowser);
    }

    // Check if a file was selected (browser just closed with a selection)
    if (!s_fileBrowser.isOpen && s_activeBrowser != FB_NONE) {
        HandleFileSelection();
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
