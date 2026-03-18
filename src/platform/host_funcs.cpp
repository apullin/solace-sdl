#include "platform.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <climits>

#ifndef _WIN32
#include <unistd.h>
#include <libgen.h>
#endif

#ifndef MAX_PATH
#define MAX_PATH 1024
#endif

extern "C" {

int HostQueryTimebase(void) {
    // Return frequency of performance counter
    Uint64 freq = SDL_GetPerformanceFrequency();
    return (int)freq;
}

int32 HostGetRealTimeMS(void) {
    return (int32)SDL_GetTicks();
}

int HostIsAbsolutePath(const char *name) {
    if (!name || !name[0]) return 0;
#ifdef _WIN32
    return (name[1] == ':') || (name[0] == '\\') || (name[0] == '/');
#else
    return name[0] == '/';
#endif
}

char *HostExtractPath(const char *name) {
    static char buf[MAX_PATH];
    if (!name) { buf[0] = '\0'; return buf; }

    strncpy(buf, name, MAX_PATH - 1);
    buf[MAX_PATH - 1] = '\0';

    // Find last separator
    char *sep = strrchr(buf, '/');
#ifdef _WIN32
    char *sep2 = strrchr(buf, '\\');
    if (sep2 > sep) sep = sep2;
#endif
    if (sep) {
        *(sep + 1) = '\0';
    } else {
        buf[0] = '\0';
    }
    return buf;
}

char *HostMakeAbsolutePath(const char *name) {
    if (!name) return nullptr;
    if (strlen(name) > MAX_PATH) return nullptr;

    if (HostIsAbsolutePath(name)) {
        return strdup(name);
    } else {
        char cwd[MAX_PATH];
        if (getcwd(cwd, sizeof(cwd))) {
            int newlen = strlen(cwd) + 1 + strlen(name) + 1;
            if (newlen > MAX_PATH) return nullptr;
            char *newname = (char*)malloc(newlen);
            if (newname) snprintf(newname, newlen, "%s/%s", cwd, name);
            return newname;
        }
        return strdup(name);
    }
}

char *HostUniqueFilename(const char *dir, const char *prefix) {
    static char buf[MAX_PATH];
    static int counter = 0;
    snprintf(buf, MAX_PATH, "%s/%s%04d.tmp", dir ? dir : ".", prefix ? prefix : "sol", counter++);
    return buf;
}

// Alert/Confirm dialogs - use SDL message boxes
void UI_Alert(char *fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    fprintf(stderr, "ALERT: %s\n", buf);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Solace", buf, g_platform.window);
}

int UI_Confirm(char *fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    fprintf(stderr, "CONFIRM: %s\n", buf);

    const SDL_MessageBoxButtonData buttons[] = {
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK" },
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel" },
    };
    const SDL_MessageBoxData messageboxdata = {
        SDL_MESSAGEBOX_INFORMATION, g_platform.window, "Solace",
        buf, SDL_arraysize(buttons), buttons, nullptr
    };
    int buttonid = 0;
    SDL_ShowMessageBox(&messageboxdata, &buttonid);
    return buttonid;
}

int UI_DbgAlert(char *fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    fprintf(stderr, "DEBUG ALERT: %s\n", buf);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Solace - Debug", buf, g_platform.window);
    return 0;
}

} // extern "C"
