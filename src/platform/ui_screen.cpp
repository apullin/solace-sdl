#include "platform.h"
#include <cstring>

// Display RAM starts at 0xCC00 in the Sol-20 memory map.
// The core calls UI_UpdateDisplay with offset = (Addr & 0x03FF),
// so offset 0..1023 maps to memimage[0xCC00..0xCFFF].
static const int DISPLAY_RAM_BASE = 0xCC00;

// Blink rate ~3 Hz.  We toggle every BLINK_PERIOD frames.
// At 60 fps, ~10 frames per toggle = ~3 Hz blink rate.
static const int BLINK_PERIOD = 10;

// Local blink state
static int blinkCounter = 0;
static int blinkMask = 1;  // 1 = cursor visible this phase

// Color schemes: {foreground, background} in ARGB8888
static const uint32_t colorSchemes[][2] = {
    { 0xFFFFFFFF, 0xFF000000 },  // White on black
    { 0xFF10F010, 0xFF000000 },  // Green on black  (matches original RGB)
    { 0xFFD0D000, 0xFF000000 },  // Amber on black  (matches original RGB)
};

// ---------------------------------------------------------------------------
// Render one character cell at (col, dispRow) into screenPixels[].
//
// Character generator format (from charset_6574.c header):
//   - 13 bytes per character (13 scanlines)
//   - 7 active pixel bits per byte in bits [6:0]
//   - bit 7 of each font byte is unused (always 0)
//   - bit 6 = leftmost pixel, bit 0 = rightmost pixel
//   - Character cell on screen is 9 pixels wide:
//       columns 0..6 = font bits 6..0
//       column 7     = always background (padding)
//       column 8     = always background (inter-character gap)
//
// Inverse video:
//   - bit 7 of the character code selects inverse video
//   - Whether inverse is actually displayed depends on dipswitch 1:
//       SW1_SOLIDCUR: inverse is always shown
//       SW1_BLINKCUR: inverse blinks on/off
//       neither set:  inverse chars display as normal (no cursor)
//   - In ALTNOW font mode, inverse is never applied
//
// Control character blanking:
//   - If SW1_BLANKCTL is set, chars with code < 0x20 display as spaces
//
// Scroll:
//   - scrollbase specifies which memory row appears at the top of the screen
//   - scrollshade specifies how many top rows are blanked
//   - Memory row for display row d:
//       memrow = (d + scrollbase - scrollshade) & 0xF
// ---------------------------------------------------------------------------
static void renderChar(int col, int dispRow, byte data) {
    int dip1 = Sys_GetDipswitch(1);

    bool isInverse = (data & 0x80) != 0;
    int charCode = data & 0x7F;

    // Control character blanking
    if ((dip1 & SW1_BLANKCTL) && (charCode < 0x20)) {
        charCode = 0x20;
    }

    // Determine whether inverse video should be shown.
    // In the original: inverse is shown if SW1_SOLIDCUR is set,
    // OR if (SW1_BLINKCUR is set AND blinkMask is on).
    // If neither cursor mode, inverse chars appear as normal.
    bool showInverse = false;
    if (isInverse) {
        bool obeyInv = (dip1 & SW1_SOLIDCUR)
                     || ((dip1 & SW1_BLINKCUR) && blinkMask);
        showInverse = obeyInv;
    }

    // Scroll shade: rows above scrollshade are blanked
    if (dispRow < g_platform.scrollShade) {
        charCode = 0x20;
        showInverse = false;
    }

    // Select character set
    uint8* charset = charset_6574;
    switch (g_platform.activeCharset) {
        case 1: charset = charset_6575; break;
    }

    // Determine colors
    int colorIdx = g_platform.displayColor;
    if (colorIdx < 0 || colorIdx > 2) colorIdx = 0;
    uint32_t fg = colorSchemes[colorIdx][0];
    uint32_t bg = colorSchemes[colorIdx][1];

    // Polarity switch (SW1_POLARITY swaps fg/bg globally)
    if (!(dip1 & SW1_POLARITY)) {
        uint32_t tmp = fg; fg = bg; bg = tmp;
    }

    // Apply inverse video
    if (showInverse) {
        uint32_t tmp = fg; fg = bg; bg = tmp;
    }

    int pitch = SOL_COLS * CHAR_WIDTH;
    int baseY = dispRow * CHAR_HEIGHT;
    int baseX = col * CHAR_WIDTH;

    // Render 13 scanlines x 9 pixel columns
    // Font uses all 8 bits: bit 7 (MSB) = leftmost pixel, bit 0 = 8th pixel
    // 9th column is always blank (inter-character gap)
    for (int y = 0; y < CHAR_HEIGHT; y++) {
        uint8_t fontByte = charset[charCode * 13 + y];
        for (int x = 0; x < CHAR_WIDTH; x++) {
            bool pixel;
            if (x < 8) {
                pixel = ((fontByte >> (7 - x)) & 1) != 0;
            } else {
                pixel = false;  // 9th column gap
            }
            g_platform.screenPixels[(baseY + y) * pitch + (baseX + x)] =
                pixel ? fg : bg;
        }
    }
}

// Redraw entire screen from display memory, accounting for scroll
static void refreshScreen() {
    for (int dispRow = 0; dispRow < SOL_ROWS; dispRow++) {
        // Map display row to memory row using scroll registers
        // (same formula as blit_row in original)
        int memRow = (dispRow + g_platform.scrollBase - g_platform.scrollShade) & 0xF;
        for (int col = 0; col < SOL_COLS; col++) {
            byte ch = memimage[DISPLAY_RAM_BASE + memRow * SOL_COLS + col];
            renderChar(col, dispRow, ch);
        }
    }
}

// Called every frame to update blink state and upload texture
void Screen_Init() {
    g_platform.displayTexture = SDL_CreateTexture(
        g_platform.renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        SOL_COLS * CHAR_WIDTH,
        SOL_ROWS * CHAR_HEIGHT
    );
    memset(g_platform.screenPixels, 0, sizeof(g_platform.screenPixels));
    g_platform.screenDirty = true;
    blinkCounter = 0;
    blinkMask = 1;
}

void Screen_Shutdown() {
    if (g_platform.displayTexture) {
        SDL_DestroyTexture(g_platform.displayTexture);
        g_platform.displayTexture = nullptr;
    }
}

// Update blink state; called once per frame from Screen_Render.
// When blink toggles, we must redraw any inverse characters.
static void updateBlinkState() {
    blinkCounter++;
    if (blinkCounter >= BLINK_PERIOD) {
        blinkCounter = 0;
        int oldMask = blinkMask;
        blinkMask = !blinkMask;

        // If blink cursor mode is active, we need to redraw inverse chars
        int dip1 = Sys_GetDipswitch(1);
        if ((dip1 & SW1_BLINKCUR) && (oldMask != blinkMask)) {
            // Scan display memory for inverse characters and redraw them
            for (int offset = 0; offset < 1024; offset++) {
                byte data = memimage[DISPLAY_RAM_BASE + offset];
                if (data & 0x80) {
                    int memRow = offset >> 6;   // 0..15
                    int col    = offset & 0x3F; // 0..63
                    // Convert memory row to display row
                    int dispRow = (memRow - g_platform.scrollBase + g_platform.scrollShade) & 0xF;
                    renderChar(col, dispRow, data);
                }
            }
        }
    }
}

void Screen_Render() {
    // Update cursor blink
    updateBlinkState();

    if (g_platform.screenDirty) {
        refreshScreen();
        g_platform.screenDirty = false;
    }

    // Upload pixels to texture
    SDL_UpdateTexture(g_platform.displayTexture, nullptr,
                      g_platform.screenPixels,
                      SOL_COLS * CHAR_WIDTH * sizeof(uint32_t));

    // Get window size for centering
    int winW, winH;
    SDL_GetRendererOutputSize(g_platform.renderer, &winW, &winH);

    // Source dimensions (texture pixels)
    float srcW = (float)(SOL_COLS * CHAR_WIDTH);   // 576
    float srcH = (float)(SOL_ROWS * CHAR_HEIGHT);  // 208

    // Apply pixel aspect ratio (PAR) to get the desired display proportions.
    // On the real Sol-20, characters were 9 wide x 13 tall but displayed
    // on a CRT that stretched them horizontally.
    float par;  // width multiplier
    switch (g_platform.aspectMode) {
        default:
        case 0: par = 1.0f;                    break;  // 1:1 square pixels
        case 1: par = 4.0f/3.0f * srcH/srcW;  break;  // 4:3 CRT
    }

    float targetW = srcW * par;  // desired display width at 1x scale
    float targetH = srcH;        // height unchanged

    // Scale to fit window, maintaining the adjusted aspect ratio
    float availH = (float)(winH - 40);  // leave room for menu bar
    float scaleX = (float)winW / targetW;
    float scaleY = availH / targetH;
    float scale = (scaleX < scaleY) ? scaleX : scaleY;
    if (scale < 1.0f) scale = 1.0f;

    int dispW = (int)(targetW * scale);
    int dispH = (int)(targetH * scale);
    int dispX = (winW - dispW) / 2;
    int dispY = 25 + ((int)availH - dispH) / 2;  // offset for menu bar

    SDL_Rect dstRect = { dispX, dispY, dispW, dispH };
    SDL_RenderCopy(g_platform.renderer, g_platform.displayTexture, nullptr, &dstRect);
}

void Screen_Invalidate() {
    g_platform.screenDirty = true;
}

// --- Core callbacks ---

// Called by the core emulator when a byte of display RAM changes.
// offset is 0..1023 (Addr & 0x03FF), data is the new value.
extern "C" void UI_UpdateDisplay(int offset, byte data) {
    ASSERT(offset >= 0 && offset < 1024);

    int memRow = (offset >> 6);     // 0..15
    int col    = (offset & 0x3F);   // 0..63

    // Convert memory row to display row (inverse of blit_row's mapping):
    //   memrow = (disprow + scrollbase - scrollshade) & 0xF
    //   => disprow = (memrow - scrollbase + scrollshade) & 0xF
    int dispRow = (memRow - g_platform.scrollBase + g_platform.scrollShade) & 0xF;

    renderChar(col, dispRow, data);
    // screenPixels updated directly; texture will be uploaded next frame
}

extern "C" void UI_InvalidateScreen(void) {
    g_platform.screenDirty = true;
}

extern "C" int UI_OutFFTickle(void) {
    // Toggle between main and alt font (not yet fully implemented,
    // but mark screen dirty so it redraws)
    g_platform.screenDirty = true;
    return 0;
}

extern "C" void UI_UpdateScrollBase(int scrollshade, int scrollbase) {
    if (scrollbase == g_platform.scrollBase &&
        scrollshade == g_platform.scrollShade) {
        return;  // no change
    }
    g_platform.scrollShade = scrollshade;
    g_platform.scrollBase = scrollbase;
    g_platform.screenDirty = true;
}
