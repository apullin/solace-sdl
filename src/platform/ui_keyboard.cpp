// Solace 3.2 -- SDL2 keyboard handler
// Port of the original Win32 winmain_kb.c keyboard interface.
//
// The Sol-20 keyboard sends 8-bit codes. Some keys generate control codes
// (0x01-0x1F), and there are special function keys with codes >= 0x80.
//
// PC key mapping:
//    KEY       Sol Code   PC Key
//    --------  --------   ------
//    REPEAT    (special)  F1
//    MODE      0x80       F2
//    CLEAR     0x8B       F3
//    LOAD      0x8C       F4
//    UP        0x97       Arrow Up
//    DOWN      0x9A       Arrow Down
//    LEFT      0x81       Arrow Left
//    RIGHT     0x93       Arrow Right
//    HOME      0x8E       Home
//    DEL       0x7F       Delete (no shift)
//    DEL       0x5F (_)   Delete (with shift)
//
// Caps Lock + REPEAT (F1) causes a machine reset.
// F5 toggles the debugger run/halt state.

#include "platform.h"

// ========== keyboard state ==========

static struct {
    byte lastkeycode;       // last keyboard character sent
    int  lastvkeycode;      // SDL keycode that generated it (-1 = none)
} keystate = { 0, -1 };

// Track whether we are currently ignoring text input because we already
// handled the key in KEYDOWN (e.g. Ctrl+key, or a special/function key).
static bool suppress_textinput = false;


// ========== helper: send a key to the emulator ==========

static void SendKey(byte code, int sdlkey)
{
    keystate.lastkeycode  = code;
    keystate.lastvkeycode = sdlkey;
    Sys_Keypress(code);
}


// ========== main event handler ==========

void Keyboard_HandleEvent(const SDL_Event& event)
{
    // ----- SDL_KEYDOWN -----
    if (event.type == SDL_KEYDOWN) {
        SDL_Keycode key = event.key.keysym.sym;
        Uint16 mod = event.key.keysym.mod;
        bool isRepeat = (event.key.repeat != 0);

        // The Sol-20 has no typematic repeat. Repeating only happens when
        // the REPEAT key (mapped to F1) is held simultaneously.  We block
        // SDL typematic repeats unless F1 is currently pressed.
        const Uint8* scanstate = SDL_GetKeyboardState(nullptr);
        if (isRepeat && !scanstate[SDL_SCANCODE_F1])
            return;

        // By default, assume KEYDOWN will NOT produce a TEXTINPUT that we
        // want to use.  We set this to false only for keys that should be
        // handled via TEXTINPUT (i.e. normal printable characters without
        // Ctrl held).
        suppress_textinput = true;

        switch (key) {

        // --- F1: REPEAT key ---
        // Caps Lock + F1 (first press) triggers reset.
        // Otherwise, if a previous key is still held, re-send it.
        case SDLK_F1:
            if (scanstate[SDL_SCANCODE_CAPSLOCK] && !isRepeat) {
                Sys_Reset(1);  // warm reset
                return;
            }
            // If we pressed F1 while a normal key is still held, repeat it
            if (keystate.lastvkeycode >= 0) {
                int sc = SDL_GetScancodeFromKey((SDL_Keycode)keystate.lastvkeycode);
                if (sc > 0 && scanstate[sc]) {
                    Sys_Keypress(keystate.lastkeycode);
                }
            } else {
                keystate.lastvkeycode = -1;
            }
            return;

        // --- Caps Lock: also check for reset combo ---
        case SDLK_CAPSLOCK:
            if (scanstate[SDL_SCANCODE_F1] && !isRepeat) {
                Sys_Reset(1);  // warm reset
                return;
            }
            return;

        // --- F2: MODE SELECT (0x80) ---
        case SDLK_F2:
            SendKey(0x80, SDLK_F2);
            return;

        // --- F3: CLEAR SCREEN (0x8B) ---
        case SDLK_F3:
            SendKey(0x8B, SDLK_F3);
            return;

        // --- F4: LOAD (0x8C) ---
        case SDLK_F4:
            SendKey(0x8C, SDLK_F4);
            return;

        // --- F5: debugger run/halt toggle ---
        case SDLK_F5:
            if (!isRepeat) {
                Sys_DbgNotify(RUN_KEY, 0);
            }
            return;

        // --- F6: debugger step over ---
        case SDLK_F6:
            if (!isRepeat) {
                Sys_DbgNotify(STEP_KEY, 1);
            }
            return;

        // --- F7: debugger step into ---
        case SDLK_F7:
            if (!isRepeat) {
                Sys_DbgNotify(STEPI_KEY, 1);
            }
            return;

        // --- Arrow keys: Sol-20 cursor codes ---
        case SDLK_UP:
            SendKey(0x97, SDLK_UP);
            return;

        case SDLK_DOWN:
            SendKey(0x9A, SDLK_DOWN);
            return;

        case SDLK_LEFT:
            SendKey(0x81, SDLK_LEFT);
            return;

        case SDLK_RIGHT:
            SendKey(0x93, SDLK_RIGHT);
            return;

        // --- Home ---
        case SDLK_HOME:
            SendKey(0x8E, SDLK_HOME);
            return;

        // --- Delete: 0x7F normally, 0x5F ('_') with Shift ---
        case SDLK_DELETE:
            if (mod & KMOD_SHIFT)
                SendKey(0x5F, SDLK_DELETE);
            else
                SendKey(0x7F, SDLK_DELETE);
            return;

        // --- Control characters that don't generate TEXTINPUT ---
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            SendKey(0x0D, key);
            return;

        case SDLK_BACKSPACE:
            SendKey(0x08, SDLK_BACKSPACE);
            return;

        case SDLK_ESCAPE:
            SendKey(0x1B, SDLK_ESCAPE);
            return;

        case SDLK_TAB:
            SendKey(0x09, SDLK_TAB);
            return;

        default:
            break;
        }

        // --- Ctrl+key combinations ---
        // When Ctrl is held, we generate control codes directly from KEYDOWN
        // because SDL_TEXTINPUT does not fire for most Ctrl combinations.
        if (mod & KMOD_CTRL) {
            // Ctrl+Shift+2 = NUL (0x00) -- special case from the original
            // (Windows doesn't generate WM_CHAR for Ctrl+@, which is Ctrl+Shift+2)
            if (key == SDLK_2 && (mod & KMOD_SHIFT)) {
                SendKey(0x00, SDLK_2);
                return;
            }

            // Ctrl + letter: 0x01 (A) through 0x1A (Z)
            if (key >= SDLK_a && key <= SDLK_z) {
                byte code = (byte)(key - SDLK_a + 1);
                SendKey(code, key);
                return;
            }

            // Ctrl + digits: on the Sol-20, Ctrl+0 = 0x00, Ctrl+1..9 = 0x01..0x09
            if (key >= SDLK_0 && key <= SDLK_9) {
                byte code = (byte)(key - SDLK_0);
                SendKey(code, key);
                return;
            }

            // Ctrl + special punctuation (from Sol-20 keyboard table):
            //   Ctrl+[ = 0x1B (ESC), Ctrl+\ = 0x1C, Ctrl+] = 0x1D,
            //   Ctrl+^ = 0x1E, Ctrl+_ (Ctrl+Shift+-) = 0x1F
            //   Ctrl+@ (Ctrl+Shift+2) = 0x00 (handled above)
            //   Ctrl+- = 0x0D, Ctrl+; = 0x0B, Ctrl+: (Ctrl+Shift+;) = 0x0A
            //   Ctrl+, = 0x0C, Ctrl+. = 0x0E, Ctrl+/ = 0x0F
            //   Ctrl+Space = 0x00
            switch (key) {
                case SDLK_LEFTBRACKET:  SendKey(0x1B, key); return;  // Ctrl+[
                case SDLK_BACKSLASH:    SendKey(0x1C, key); return;  // Ctrl+'\'
                case SDLK_RIGHTBRACKET: SendKey(0x1D, key); return;  // Ctrl+]
                case SDLK_MINUS:
                    if (mod & KMOD_SHIFT)
                        SendKey(0x1F, key);  // Ctrl+Shift+- = Ctrl+_ = 0x1F
                    else
                        SendKey(0x0D, key);  // Ctrl+- = 0x0D
                    return;
                case SDLK_6:
                    if (mod & KMOD_SHIFT)
                        SendKey(0x1E, key);  // Ctrl+^ (Ctrl+Shift+6) = 0x1E
                    return;
                case SDLK_SEMICOLON:
                    if (mod & KMOD_SHIFT)
                        SendKey(0x0A, key);  // Ctrl+: = 0x0A
                    else
                        SendKey(0x0B, key);  // Ctrl+; = 0x0B
                    return;
                case SDLK_COMMA:        SendKey(0x0C, key); return;  // Ctrl+,
                case SDLK_PERIOD:       SendKey(0x0E, key); return;  // Ctrl+.
                case SDLK_SLASH:        SendKey(0x0F, key); return;  // Ctrl+/
                case SDLK_SPACE:        SendKey(0x00, key); return;  // Ctrl+Space
                default: break;
            }

            // Any other Ctrl combo: suppress text input, but don't send anything
            return;
        }

        // --- Normal printable key (no Ctrl) ---
        // Let SDL_TEXTINPUT handle it -- it correctly applies Shift, Caps Lock,
        // and keyboard layout to produce the right character.
        suppress_textinput = false;
        return;
    }

    // ----- SDL_TEXTINPUT -----
    // This is the equivalent of WM_CHAR in the original Windows code.
    // SDL fires this for normal character input, already translated by the OS
    // keyboard layout and modifier state.
    if (event.type == SDL_TEXTINPUT) {
        if (suppress_textinput)
            return;

        const char* text = event.text.text;
        // We only handle single-byte ASCII characters
        if (text[0] && !text[1]) {
            byte ch = (byte)text[0];
            // Send any printable ASCII character (and DEL=0x7F if it gets here).
            // SendKey updates state tracking AND calls Sys_Keypress.
            if (ch <= 0x7F) {
                SendKey(ch, SDL_GetKeyFromName(text));
            }
        }
        return;
    }
}


// ========== UI_KBResetState ==========
// Called by the core emulator to poll whether the reset key combo is active.
// Returns non-zero if reset should be held asserted.
// Original: (F1 held) && (Caps Lock held), or dipswitch bit.

extern "C" int UI_KBResetState(void)
{
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    return (state[SDL_SCANCODE_F1] && state[SDL_SCANCODE_CAPSLOCK])
        || (Sys_GetDipswitch(1) & 1);
}


// ========== UI_HandleMessages ==========
// Called by the core's main loop to pump SDL events, dispatch keyboard input
// to the emulator, and render one ImGui frame.

extern "C" int UI_HandleMessages(int *done)
{
    SDL_Event event;
    bool hadEvent = false;

    while (SDL_PollEvent(&event)) {
        hadEvent = true;

        // Let ImGui process the event first
        ImGui_ImplSDL2_ProcessEvent(&event);

        switch (event.type) {
            case SDL_QUIT:
                *done = 1;
                g_platform.running = false;
                return 0;

            case SDL_KEYDOWN:
            case SDL_KEYUP:
            case SDL_TEXTINPUT:
                // Only send to emulator if ImGui doesn't want keyboard
                if (!ImGui::GetIO().WantCaptureKeyboard) {
                    Keyboard_HandleEvent(event);
                }
                break;

            default:
                break;
        }
    }

    // Render an ImGui frame during message processing
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    // Draw ImGui UI
    Toolbar_Render();
    if (g_platform.showDebugger) Debugger_Render();
    if (g_platform.showOptions) Options_Render();
    if (g_platform.showTape[0] || g_platform.showTape[1]) Tape_Render();
    if (g_platform.showDisk) Disk_Render();

    // Status bar
    {
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImVec2 statusPos = ImVec2(viewport->Pos.x, viewport->Pos.y + viewport->Size.y - 25);
        ImGui::SetNextWindowPos(statusPos);
        ImGui::SetNextWindowSize(ImVec2(viewport->Size.x, 25));
        ImGui::Begin("##StatusBar", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoSavedSettings);

        if (g_platform.statusTimer > 0) {
            ImGui::Text("%s", g_platform.statusMsg);
            g_platform.statusTimer--;
        } else {
            ImGui::Text("%s", g_platform.speedMsg);
        }
        ImGui::End();
    }

    ImGui::Render();

    // Clear and render
    SDL_SetRenderDrawColor(g_platform.renderer, 30, 30, 30, 255);
    SDL_RenderClear(g_platform.renderer);

    Screen_Render();

    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), g_platform.renderer);
    SDL_RenderPresent(g_platform.renderer);

    return hadEvent ? 1 : 0;
}
