// Solace 3.2 -- SOL-20 Emulator (SDL2 port)
// Settings persistence: save/load solace.ini
//
// Simple INI file reader/writer matching the original Windows version's
// key names where practical.  No external library needed.

#include "platform.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>

// ---------------------------------------------------------------------------
// INI helpers
// ---------------------------------------------------------------------------

static const char* INI_FILENAME = "solace.ini";

// Trim leading and trailing whitespace in-place; return pointer into buf.
static char* trim(char* buf) {
    while (*buf && isspace((unsigned char)*buf)) buf++;
    char* end = buf + strlen(buf);
    while (end > buf && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
    return buf;
}

// ---------------------------------------------------------------------------
// Settings_Load -- read solace.ini and apply values to the emulator core
// ---------------------------------------------------------------------------
void Settings_Load() {
    FILE* fp = fopen(INI_FILENAME, "r");
    if (!fp) {
        printf("No settings file (%s) found, using defaults.\n", INI_FILENAME);
        return;
    }

    printf("Loading settings from %s\n", INI_FILENAME);

    char line[512];
    char section[64] = {};

    while (fgets(line, sizeof(line), fp)) {
        char* p = trim(line);

        // Skip blank lines and comments
        if (*p == '\0' || *p == ';' || *p == '#')
            continue;

        // Section header
        if (*p == '[') {
            char* end = strchr(p, ']');
            if (end) {
                *end = '\0';
                snprintf(section, sizeof(section), "%s", p + 1);
            }
            continue;
        }

        // key=value
        char* eq = strchr(p, '=');
        if (!eq) continue;

        *eq = '\0';
        char* key = trim(p);
        char* val = trim(eq + 1);

        // ---- [system] ----
        if (strcmp(section, "system") == 0) {
            if (strcmp(key, "cpu_speed") == 0) {
                int v = atoi(val);
                if (v >= MHZ_2_04 && v <= MHZ_unregulated)
                    Sys_Set8080Speed((speed_t)v);
            }
        }

        // ---- [dipswitch] ----
        else if (strcmp(section, "dipswitch") == 0) {
            unsigned int sw_val = 0;
            if (sscanf(val, "0x%x", &sw_val) == 1 || sscanf(val, "%u", &sw_val) == 1) {
                if (strcmp(key, "sw1") == 0) Sys_SetDipSwitch(1, (byte)sw_val);
                else if (strcmp(key, "sw2") == 0) Sys_SetDipSwitch(2, (byte)sw_val);
                else if (strcmp(key, "sw3") == 0) Sys_SetDipSwitch(3, (byte)sw_val);
                else if (strcmp(key, "sw4") == 0) Sys_SetDipSwitch(4, (byte)sw_val);
            }
        }

        // ---- [display] ----
        else if (strcmp(section, "display") == 0) {
            if (strcmp(key, "color") == 0) {
                int v = atoi(val);
                if (v >= 0 && v <= 2) {
                    g_platform.displayColor = v;
                    g_platform.screenDirty = true;
                }
            }
            else if (strcmp(key, "charset") == 0) {
                int v = atoi(val);
                if (v == 0 || v == 1) {
                    g_platform.activeCharset = v;
                    g_platform.screenDirty = true;
                }
            }
            else if (strcmp(key, "aspect") == 0) {
                int v = atoi(val);
                if (v >= 0 && v <= 1) g_platform.aspectMode = v;
            }
        }

        // ---- [audio] ----
        else if (strcmp(section, "audio") == 0) {
            int v = atoi(val);
            if (strcmp(key, "enabled") == 0)
                Sys_AudioSet(SFXP_ENABLE, v ? 1 : 0);
            else if (strcmp(key, "vol_intensity") == 0)
                Sys_AudioSet(SFXP_VOL_INTEN, v);
            else if (strcmp(key, "vol_fan") == 0)
                Sys_AudioSet(SFXP_VOL_FAN, v);
            else if (strcmp(key, "vol_disk") == 0)
                Sys_AudioSet(SFXP_VOL_DISK, v);
        }

        // ---- [tape] ----
        else if (strcmp(section, "tape") == 0) {
            if (strcmp(key, "realtime") == 0) {
                int v = atoi(val);
                Sys_SetTapeProp(0, TPROP_REALTIME, v ? 1 : 0);
            }
        }

        // ---- [window] ----
        else if (strcmp(section, "window") == 0) {
            if (strcmp(key, "width") == 0 || strcmp(key, "height") == 0) {
                // Defer window resize until both values are parsed --
                // we just stash them and apply after the loop.
                // (Handled below via a second pass through the same vars.)
            }
        }
    }

    // Second pass: window size.  Re-read just [window] to get both width and
    // height before calling SDL_SetWindowSize.
    rewind(fp);
    int win_w = 0, win_h = 0;
    section[0] = '\0';

    while (fgets(line, sizeof(line), fp)) {
        char* p = trim(line);
        if (*p == '\0' || *p == ';' || *p == '#') continue;

        if (*p == '[') {
            char* end = strchr(p, ']');
            if (end) { *end = '\0'; snprintf(section, sizeof(section), "%s", p + 1); }
            continue;
        }

        if (strcmp(section, "window") != 0) continue;

        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char* key = trim(p);
        char* val = trim(eq + 1);

        if (strcmp(key, "width") == 0)  win_w = atoi(val);
        if (strcmp(key, "height") == 0) win_h = atoi(val);
    }

    fclose(fp);

    if (win_w > 0 && win_h > 0 && g_platform.window) {
        SDL_SetWindowSize(g_platform.window, win_w, win_h);
        SDL_SetWindowPosition(g_platform.window,
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

// ---------------------------------------------------------------------------
// Settings_Save -- write current emulator state to solace.ini
// ---------------------------------------------------------------------------
void Settings_Save() {
    FILE* fp = fopen(INI_FILENAME, "w");
    if (!fp) {
        snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
                 "Failed to write %s", INI_FILENAME);
        g_platform.statusTimer = 120;
        return;
    }

    fprintf(fp, "; Solace 3.2 settings\n\n");

    // [system]
    fprintf(fp, "[system]\n");
    fprintf(fp, "cpu_speed=%d\n\n", (int)Sys_Get8080Speed());

    // [dipswitch]
    fprintf(fp, "[dipswitch]\n");
    fprintf(fp, "sw1=0x%02X\n", Sys_GetDipswitch(1));
    fprintf(fp, "sw2=0x%02X\n", Sys_GetDipswitch(2));
    fprintf(fp, "sw3=0x%02X\n", Sys_GetDipswitch(3));
    fprintf(fp, "sw4=0x%02X\n\n", Sys_GetDipswitch(4));

    // [display]
    fprintf(fp, "[display]\n");
    fprintf(fp, "color=%d\n", g_platform.displayColor);
    fprintf(fp, "charset=%d\n", g_platform.activeCharset);
    fprintf(fp, "aspect=%d\n\n", g_platform.aspectMode);

    // [audio]
    int audio_enabled = 0, vol_inten = 0, vol_fan = 0, vol_disk = 0;
    Sys_AudioGet(SFXP_ENABLE,    &audio_enabled);
    Sys_AudioGet(SFXP_VOL_INTEN, &vol_inten);
    Sys_AudioGet(SFXP_VOL_FAN,   &vol_fan);
    Sys_AudioGet(SFXP_VOL_DISK,  &vol_disk);

    fprintf(fp, "[audio]\n");
    fprintf(fp, "enabled=%d\n", audio_enabled);
    fprintf(fp, "vol_intensity=%d\n", vol_inten);
    fprintf(fp, "vol_fan=%d\n", vol_fan);
    fprintf(fp, "vol_disk=%d\n\n", vol_disk);

    // [tape]
    int realtime = 0;
    Sys_GetTapeProp(0, TPROP_REALTIME, &realtime);

    fprintf(fp, "[tape]\n");
    fprintf(fp, "realtime=%d\n\n", realtime);

    // [window]
    int win_w = 0, win_h = 0;
    if (g_platform.window) {
        SDL_GetWindowSize(g_platform.window, &win_w, &win_h);
    }

    fprintf(fp, "[window]\n");
    fprintf(fp, "width=%d\n", win_w);
    fprintf(fp, "height=%d\n", win_h);

    fclose(fp);

    snprintf(g_platform.statusMsg, sizeof(g_platform.statusMsg),
             "Settings saved to %s", INI_FILENAME);
    g_platform.statusTimer = 60;
}
