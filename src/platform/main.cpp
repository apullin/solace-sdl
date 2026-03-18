#include "platform.h"
#include <cstdio>

PlatformState g_platform;

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    // Initialize SDL
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // Create window
    g_platform.window = SDL_CreateWindow(
        "Solace 3.2 - SOL-20 Emulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        DISPLAY_WIDTH + 20, DISPLAY_HEIGHT + 80,  // extra for menu/status
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    if (!g_platform.window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // Create renderer
    g_platform.renderer = SDL_CreateRenderer(
        g_platform.window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!g_platform.renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(g_platform.window);
        SDL_Quit();
        return 1;
    }

    // Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();

    ImGui_ImplSDL2_InitForSDLRenderer(g_platform.window, g_platform.renderer);
    ImGui_ImplSDLRenderer2_Init(g_platform.renderer);

    // Initialize platform subsystems
    Screen_Init();
    Audio_Init();

    // Initialize and run the emulator core
    printf("Initializing Solace 3.2 SOL-20 emulator...\n");
    Sys_Init();
    Settings_Load();         // apply saved settings before first reset
    Sys_Reset(0);            // cold boot (clears all memory)
    Sys_LoadDefaultROM();    // load ROM AFTER reset (reset wipes memory)

    // This blocks until quit - the core calls UI_HandleMessages() in its loop
    Sys_DoTimeSlicing();

    // Cleanup
    Audio_Shutdown();
    Screen_Shutdown();

    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(g_platform.renderer);
    SDL_DestroyWindow(g_platform.window);
    SDL_Quit();

    return 0;
}
