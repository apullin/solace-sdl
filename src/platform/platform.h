#pragma once

#include <SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

// Forward declare core types and functions (C linkage)
extern "C" {
#include "solace.h"
#include "solace_intf.h"
#include "solace_types.h"
}

// Sol-20 display dimensions
constexpr int SOL_COLS = 64;
constexpr int SOL_ROWS = 16;
constexpr int CHAR_WIDTH = 9;
constexpr int CHAR_HEIGHT = 13;
constexpr int DISPLAY_SCALE = 2;
constexpr int DISPLAY_WIDTH = SOL_COLS * CHAR_WIDTH * DISPLAY_SCALE;   // 1152
constexpr int DISPLAY_HEIGHT = SOL_ROWS * CHAR_HEIGHT * DISPLAY_SCALE; // 416

// Global SDL state
struct PlatformState {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* displayTexture = nullptr;  // Sol-20 screen
    bool running = true;
    bool showDebugger = false;
    bool showOptions = false;
    bool showTape[2] = {false, false};
    bool showDisk = false;

    // Screen state
    uint32_t screenPixels[SOL_COLS * CHAR_WIDTH * SOL_ROWS * CHAR_HEIGHT] = {};
    bool screenDirty = true;
    int scrollBase = 0;
    int scrollShade = 0;
    int activeCharset = 0;   // 0=6574, 1=6575
    int displayColor = 0;    // 0=white, 1=green, 2=amber
    int aspectMode = 0;      // 0=1:1 (square pixels), 1=4:3 CRT

    // Status
    char statusMsg[256] = {};
    int statusTimer = 0;
    char speedMsg[128] = {};

    // Audio
    SDL_AudioDeviceID audioDevice = 0;
};

extern PlatformState g_platform;

// Platform subsystem init/shutdown
void Screen_Init();
void Screen_Shutdown();
void Screen_Render();  // called each frame to blit displayTexture
void Screen_Invalidate();

void Keyboard_HandleEvent(const SDL_Event& event);

void Audio_Init();
void Audio_Shutdown();

void Toolbar_Render();   // ImGui menu bar
void Options_Render();   // ImGui options window
void Debugger_Render();  // ImGui debugger window
void Tape_Render();      // ImGui tape windows
void Disk_Render();      // ImGui disk window

// File browser (ImGui modal dialog)
struct FileBrowser {
    bool isOpen = false;
    char currentDir[1024] = {};
    char selectedFile[1024] = {};
    char filter[256] = {};
    char title[64] = {};
    bool fileSelected = false;
};

void FileBrowser_Open(FileBrowser* fb, const char* title, const char* startDir, const char* filter);
void FileBrowser_Render(FileBrowser* fb);

// Settings persistence (solace.ini)
void Settings_Load();   // Called once at startup, after Sys_Init but before Sys_Reset
void Settings_Save();   // Called when user clicks Options > Save Options
