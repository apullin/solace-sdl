#include "platform.h"

// ---------------------------------------------------------------------------
// Helper: draw a separator with a label
// ---------------------------------------------------------------------------
static void SectionHeader(const char* label) {
    ImGui::Spacing();
    ImGui::SeparatorText(label);
}

// ---------------------------------------------------------------------------
// Tab 1: DIP Switch 1 -- Display options
// ---------------------------------------------------------------------------
static void Tab_DipSwitch1() {
    byte dip = Sys_GetDipswitch(1);

    ImGui::TextWrapped(
        "SW-1 controls display generation options.");
    ImGui::Spacing();

    // Bit 2 (0x04): Blank control characters
    {
        bool val = (dip & SW1_BLANKCTL) != 0;
        if (ImGui::Checkbox("Blank control characters (SW1-3)", &val)) {
            byte newdip = (byte)(val ? (dip | SW1_BLANKCTL)
                                     : (dip & ~SW1_BLANKCTL));
            Sys_SetDipSwitch(1, newdip);
            UI_InvalidateScreen();
        }
    }

    // Bit 3 (0x08): Display polarity
    {
        bool val = (dip & SW1_POLARITY) != 0;
        if (ImGui::Checkbox("Normal video polarity (SW1-4)", &val)) {
            byte newdip = (byte)(val ? (dip | SW1_POLARITY)
                                     : (dip & ~SW1_POLARITY));
            Sys_SetDipSwitch(1, newdip);
            g_platform.screenDirty = true;
        }
    }

    // Bit 4 (0x10): Blinking cursor
    {
        bool val = (dip & SW1_BLINKCUR) != 0;
        if (ImGui::Checkbox("Blinking cursor (SW1-5)", &val)) {
            // Cannot have both BLINKCUR on and SOLIDCUR off simultaneously
            // (hardware conflict -- shorts output driver U88 pin 6)
            byte proposed = (byte)(val ? (dip | SW1_BLINKCUR)
                                       : (dip & ~SW1_BLINKCUR));
            if ((proposed & SW1_BLINKCUR) && !(proposed & SW1_SOLIDCUR)) {
                // This is the forbidden state
            } else {
                Sys_SetDipSwitch(1, proposed);
                UI_InvalidateScreen();
            }
        }
    }

    // Bit 5 (0x20): Solid cursor
    {
        bool val = (dip & SW1_SOLIDCUR) != 0;
        if (ImGui::Checkbox("Solid cursor (SW1-6)", &val)) {
            byte proposed = (byte)(val ? (dip | SW1_SOLIDCUR)
                                       : (dip & ~SW1_SOLIDCUR));
            if (!(proposed & SW1_SOLIDCUR) && (proposed & SW1_BLINKCUR)) {
                // Forbidden state
            } else {
                Sys_SetDipSwitch(1, proposed);
                UI_InvalidateScreen();
            }
        }
    }

    ImGui::Spacing();
    ImGui::TextWrapped(
        "Note: SW1-5 (blink) and SW1-6 (solid) cannot both be in "
        "opposing states -- the real hardware would short the output "
        "driver of U88, pin 6.");
}

// ---------------------------------------------------------------------------
// Tab 2: DIP Switch 2 -- Sense switches
// ---------------------------------------------------------------------------
static void Tab_DipSwitch2() {
    byte dip = Sys_GetDipswitch(2);

    ImGui::TextWrapped(
        "SW-2 are the user-definable sense switches. "
        "Active-low polarity (on = 0, off = 1).");
    ImGui::Spacing();

    // 8 individual bit checkboxes
    for (int i = 0; i < 8; i++) {
        char label[32];
        snprintf(label, sizeof(label), "Bit %d (SW2-%d)", i, i + 1);
        bool val = (dip >> i) & 1;
        if (ImGui::Checkbox(label, &val)) {
            byte newdip = (byte)(dip ^ (1 << i));
            Sys_SetDipSwitch(2, newdip);
        }
    }
}

// ---------------------------------------------------------------------------
// Tab 3: DIP Switch 3 -- Serial baud rate
// ---------------------------------------------------------------------------
static void Tab_DipSwitch3() {
    byte dip = Sys_GetDipswitch(3);

    ImGui::TextWrapped(
        "SW-3 controls the baud rate for the serial port. "
        "Only one switch can be on at once.");
    ImGui::Spacing();

    static const char* baudLabels[] = {
        "75 baud",   "110 baud",  "150 baud",  "300 baud",
        "600 baud",  "1200 baud", "2400 baud", "9600 baud"
    };

    for (int i = 0; i < 8; i++) {
        byte bitval = (byte)(1 << i);
        bool selected = (dip == bitval);
        if (ImGui::RadioButton(baudLabels[i], selected)) {
            Sys_SetDipSwitch(3, bitval);
        }
    }
}

// ---------------------------------------------------------------------------
// Tab 4: DIP Switch 4 -- Serial port control
// ---------------------------------------------------------------------------
static void Tab_DipSwitch4() {
    byte dip = Sys_GetDipswitch(4);

    ImGui::TextWrapped(
        "SW-4 controls serial port configuration.");
    ImGui::Spacing();

    // Bit 0 (0x01): Odd parity
    {
        bool val = (dip & 0x01) != 0;
        if (ImGui::Checkbox("Odd parity (SW4-1)", &val)) {
            Sys_SetDipSwitch(4, (byte)(dip ^ 0x01));
        }
    }

    // Bits 1-2: Data bits  (11=5b, 01=6b, 10=7b, 00=8b)
    {
        int dataBits = (dip >> 1) & 0x03;
        // Map encoded value to actual data bits
        // 00 = 8 bits, 01 = 6 bits, 10 = 7 bits, 11 = 5 bits
        static const char* dataLabels[] = {
            "8 data bits (SW4-2=0, SW4-3=0)",
            "6 data bits (SW4-2=1, SW4-3=0)",
            "7 data bits (SW4-2=0, SW4-3=1)",
            "5 data bits (SW4-2=1, SW4-3=1)"
        };
        ImGui::Spacing();
        ImGui::Text("Data bits:");
        for (int i = 0; i < 4; i++) {
            if (ImGui::RadioButton(dataLabels[i], dataBits == i)) {
                byte newdip = (byte)((dip & ~0x06) | (i << 1));
                Sys_SetDipSwitch(4, newdip);
            }
        }
    }

    ImGui::Spacing();

    // Bit 3 (0x08): One stop bit (otherwise 2)
    {
        bool val = (dip & 0x08) != 0;
        if (ImGui::Checkbox("One stop bit (otherwise 2) (SW4-4)", &val)) {
            Sys_SetDipSwitch(4, (byte)(dip ^ 0x08));
        }
    }

    // Bit 4 (0x10): Parity enable
    {
        bool val = (dip & 0x10) != 0;
        if (ImGui::Checkbox("Parity enable (SW4-5)", &val)) {
            Sys_SetDipSwitch(4, (byte)(dip ^ 0x10));
        }
    }

    // Bit 5 (0x20): Full duplex
    {
        bool val = (dip & 0x20) != 0;
        if (ImGui::Checkbox("Full duplex (SW4-6)", &val)) {
            Sys_SetDipSwitch(4, (byte)(dip ^ 0x20));
        }
    }
}

// ---------------------------------------------------------------------------
// Tab 5: CPU Speed
// ---------------------------------------------------------------------------
static void Tab_CPUSpeed() {
    speed_t speed = Sys_Get8080Speed();

    ImGui::TextWrapped("Select the emulated 8080 CPU clock rate.");
    ImGui::Spacing();

    if (ImGui::RadioButton("2.04 MHz (stock Sol-20)", speed == MHZ_2_04))
        Sys_Set8080Speed(MHZ_2_04);

    if (ImGui::RadioButton("2.38 MHz", speed == MHZ_2_38))
        Sys_Set8080Speed(MHZ_2_38);

    if (ImGui::RadioButton("2.86 MHz", speed == MHZ_2_86))
        Sys_Set8080Speed(MHZ_2_86);

    if (ImGui::RadioButton("Unregulated (maximum speed)", speed == MHZ_unregulated))
        Sys_Set8080Speed(MHZ_unregulated);
}

// ---------------------------------------------------------------------------
// Tab 6: Display (color and character set)
// ---------------------------------------------------------------------------
static void Tab_Display() {
    SectionHeader("Display Color");

    int color = g_platform.displayColor;
    if (ImGui::RadioButton("White", color == 0)) {
        g_platform.displayColor = 0;
        g_platform.screenDirty = true;
    }
    if (ImGui::RadioButton("Green", color == 1)) {
        g_platform.displayColor = 1;
        g_platform.screenDirty = true;
    }
    if (ImGui::RadioButton("Amber", color == 2)) {
        g_platform.displayColor = 2;
        g_platform.screenDirty = true;
    }

    SectionHeader("Character Set");

    int cs = g_platform.activeCharset;
    if (ImGui::RadioButton("6574 (Standard)", cs == 0)) {
        g_platform.activeCharset = 0;
        g_platform.screenDirty = true;
    }
    if (ImGui::RadioButton("6575 (Alternate)", cs == 1)) {
        g_platform.activeCharset = 1;
        g_platform.screenDirty = true;
    }

    SectionHeader("Pixel Aspect Ratio");

    int ar = g_platform.aspectMode;
    if (ImGui::RadioButton("1:1 (Square Pixels)", ar == 0))
        g_platform.aspectMode = 0;
    if (ImGui::RadioButton("4:3 CRT", ar == 1))
        g_platform.aspectMode = 1;
}

// ---------------------------------------------------------------------------
// Tab 7: Audio
// ---------------------------------------------------------------------------
static void Tab_Audio() {
    // Sound effects enable/disable
    int enabled = 0;
    Sys_AudioGet(SFXP_ENABLE, &enabled);

    bool en = (enabled != 0);
    if (ImGui::Checkbox("Enable sound effects", &en)) {
        Sys_AudioSet(SFXP_ENABLE, en ? 1 : 0);
    }

    ImGui::Spacing();

    if (!en) {
        ImGui::BeginDisabled();
    }

    // Volume: Intensity (keyboard click / general)
    {
        int vol = 0;
        Sys_AudioGet(SFXP_VOL_INTEN, &vol);
        if (ImGui::SliderInt("Intensity volume", &vol, 0, 100)) {
            Sys_AudioSet(SFXP_VOL_INTEN, vol);
        }
    }

    // Volume: Fan noise
    {
        int vol = 0;
        Sys_AudioGet(SFXP_VOL_FAN, &vol);
        if (ImGui::SliderInt("Fan volume", &vol, 0, 100)) {
            Sys_AudioSet(SFXP_VOL_FAN, vol);
        }
    }

    // Volume: Disk drive noise
    {
        int vol = 0;
        Sys_AudioGet(SFXP_VOL_DISK, &vol);
        if (ImGui::SliderInt("Disk volume", &vol, 0, 100)) {
            Sys_AudioSet(SFXP_VOL_DISK, vol);
        }
    }

    if (!en) {
        ImGui::EndDisabled();
    }
}

// ---------------------------------------------------------------------------
// Tab 8: Tape Options
// ---------------------------------------------------------------------------
static void Tab_TapeOptions() {
    ImGui::TextWrapped(
        "Configure virtual tape drive playback speed. "
        "Ultra-fast mode ignores real-time tape timing for faster loading.");
    ImGui::Spacing();

    int realtime = 0;
    Sys_GetTapeProp(0, TPROP_REALTIME, &realtime);

    if (ImGui::RadioButton("Real-time playback", realtime == 1)) {
        Sys_SetTapeProp(0, TPROP_REALTIME, 1);
    }
    if (ImGui::RadioButton("Ultra-fast playback", realtime == 0)) {
        Sys_SetTapeProp(0, TPROP_REALTIME, 0);
    }

    ImGui::Spacing();

    // Ignore baud rate mismatch
    int ignorebaud = 0;
    Sys_GetTapeProp(0, TPROP_IGNOREBAUD, &ignorebaud);
    bool ib = (ignorebaud != 0);
    if (ImGui::Checkbox("Ignore baud rate mismatch", &ib)) {
        Sys_SetTapeProp(0, TPROP_IGNOREBAUD, ib ? 1 : 0);
        Sys_SetTapeProp(1, TPROP_IGNOREBAUD, ib ? 1 : 0);
    }
}

// ---------------------------------------------------------------------------
// Main Options_Render -- draws the options window with all tabs
// ---------------------------------------------------------------------------
void Options_Render() {
    if (!g_platform.showOptions) return;

    ImGui::SetNextWindowSize(ImVec2(440, 400), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Options", &g_platform.showOptions)) {
        if (ImGui::BeginTabBar("OptionsTabs")) {
            if (ImGui::BeginTabItem("DIP SW1")) {
                Tab_DipSwitch1();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("DIP SW2")) {
                Tab_DipSwitch2();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("DIP SW3")) {
                Tab_DipSwitch3();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("DIP SW4")) {
                Tab_DipSwitch4();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("CPU")) {
                Tab_CPUSpeed();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Display")) {
                Tab_Display();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Audio")) {
                Tab_Audio();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Tape")) {
                Tab_TapeOptions();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}
