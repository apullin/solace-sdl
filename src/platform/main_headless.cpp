// Solace 3.2 -- Headless test harness for the SOL-20 emulator
//
// This provides a second platform implementation (no SDL, no ImGui)
// that reads commands from stdin and writes results to stdout.
// The emulator core runs via Sys_DoTimeSlicing(), which calls
// UI_HandleMessages() every ~10ms timeslice.  We implement that
// callback to check stdin for commands using poll().
//
// Usage:
//   echo -e "wait 500\nscreen\nquit" | ./solace_headless
//
// Command protocol (one per line on stdin):
//   type <text>        Inject each character as a keypress
//   key <hex>          Inject a single raw keycode (e.g., "key 0D")
//   screen             Dump the 64x16 display as text
//   screen_raw         Dump display with hex for non-printable chars
//   load <filename>    Load an .ent or .hex file into memory
//   exec <addr>        Set PC to hex address, resume running
//   reset              Cold reset + reload ROM
//   peek <addr>        Read byte at hex address, print hex value
//   peek_range <a> <n> Read N bytes starting at addr, hex dump
//   poke <addr> <val>  Write byte (hex) to address (hex)
//   regs               Print CPU registers
//   status             Print emulator status
//   wait <ms>          Sleep N ms (let emulator run)
//   quit               Exit

#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <cctype>
#include <climits>
#include <cerrno>

#include <unistd.h>
#include <libgen.h>
#include <poll.h>
#include <sys/time.h>

extern "C" {
#include "solace.h"
#include "solace_intf.h"
#include "hexfile.h"
}

// =====================================================================
// Display constants (must match the Sol-20 hardware)
// =====================================================================
static const int SOL_COLS = 64;
static const int SOL_ROWS = 16;
static const int DISPLAY_RAM_BASE = 0xCC00;

// =====================================================================
// Headless state
// =====================================================================
static int  g_scrollBase  = 0;
static int  g_scrollShade = 0;
static int  g_done        = 0;   // set to 1 to exit main loop

// Wait state: when a "wait <ms>" command is issued, we set a deadline
// and stop reading stdin until the deadline passes.  This lets the
// Z80 keep running while we "wait".
static int32 g_waitUntil  = 0;   // deadline in get_ms() units; 0 = not waiting

// Typeahead queue: the "type" command queues characters here.
// UI_HandleMessages() injects one character per call (~10ms apart)
// so that the Z80 has time to read each keypress from the latch.
static const int TYPEQ_SIZE = 4096;
static byte g_typeQueue[4096];
static int  g_typeHead = 0;   // next char to inject
static int  g_typeTail = 0;   // next write position

static void typeq_push(byte ch) {
    int next = (g_typeTail + 1) % TYPEQ_SIZE;
    if (next == g_typeHead)
        return;  // full -- drop character
    g_typeQueue[g_typeTail] = ch;
    g_typeTail = next;
}

static int typeq_empty(void) {
    return g_typeHead == g_typeTail;
}

static byte typeq_pop(void) {
    byte ch = g_typeQueue[g_typeHead];
    g_typeHead = (g_typeHead + 1) % TYPEQ_SIZE;
    return ch;
}

// Monotonic time base (milliseconds since process start)
static struct timeval g_startTime;

static void init_time(void) {
    gettimeofday(&g_startTime, nullptr);
}

static int32 get_ms(void) {
    struct timeval now;
    gettimeofday(&now, nullptr);
    int64_t diff_us = (int64_t)(now.tv_sec - g_startTime.tv_sec) * 1000000LL
                    + (int64_t)(now.tv_usec - g_startTime.tv_usec);
    return (int32)(diff_us / 1000);
}

// =====================================================================
// Command processing -- called from UI_HandleMessages()
// =====================================================================

// =====================================================================
// Line-buffered non-blocking stdin reader
//
// When stdin is a pipe, all data may arrive at once.  A single read()
// can pull everything into our buffer, after which poll() sees nothing.
// So we do our own buffering: read() when poll() says data is ready,
// append to a ring buffer, then pop complete lines on demand.
// =====================================================================
#include <fcntl.h>

static const int INBUF_SIZE = 8192;
static char  g_inbuf[8192];
static int   g_inbufLen = 0;
static bool  g_stdinEOF = false;

// Try to read more data from stdin (non-blocking).
static void stdin_fill(void) {
    if (g_stdinEOF)
        return;

    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;

    int ret = poll(&pfd, 1, 0);
    if (ret <= 0)
        return;

    if (pfd.revents & POLLIN) {
        int space = INBUF_SIZE - g_inbufLen - 1;
        if (space <= 0) return;
        ssize_t n = read(STDIN_FILENO, g_inbuf + g_inbufLen, space);
        if (n > 0) {
            g_inbufLen += n;
            g_inbuf[g_inbufLen] = '\0';
        } else if (n == 0) {
            // EOF
            g_stdinEOF = true;
        }
    } else if (pfd.revents & (POLLHUP | POLLERR)) {
        g_stdinEOF = true;
    }
}

// Pop one complete line from the buffer.
// Returns 1 if a line was extracted, 0 if no complete line is available.
// On EOF with no pending data, writes "quit" and returns 1.
static int read_stdin_line(char *buf, int bufsize) {
    stdin_fill();

    // Search for newline in buffer
    char *nl = (char *)memchr(g_inbuf, '\n', g_inbufLen);
    if (!nl) {
        // No complete line.  If EOF, return whatever is left as a line,
        // or synthesize "quit" if nothing is left.
        if (g_stdinEOF) {
            if (g_inbufLen > 0) {
                int len = g_inbufLen < (bufsize - 1) ? g_inbufLen : (bufsize - 1);
                memcpy(buf, g_inbuf, len);
                buf[len] = '\0';
                g_inbufLen = 0;
                // Strip trailing CR/LF
                while (len > 0 && (buf[len-1] == '\r' || buf[len-1] == '\n'))
                    buf[--len] = '\0';
                return 1;
            } else {
                strcpy(buf, "quit");
                return 1;
            }
        }
        return 0;
    }

    // Extract the line (up to but not including the newline)
    int lineLen = (int)(nl - g_inbuf);
    int copyLen = lineLen < (bufsize - 1) ? lineLen : (bufsize - 1);
    memcpy(buf, g_inbuf, copyLen);
    buf[copyLen] = '\0';

    // Remove the line + newline from the buffer
    int consumed = lineLen + 1;
    g_inbufLen -= consumed;
    if (g_inbufLen > 0)
        memmove(g_inbuf, g_inbuf + consumed, g_inbufLen);
    g_inbuf[g_inbufLen] = '\0';

    // Strip trailing CR
    while (copyLen > 0 && buf[copyLen - 1] == '\r')
        buf[--copyLen] = '\0';

    return 1;
}

// Dump the 64x16 screen contents as text.
// Characters are read from memimage[0xCC00..0xCFFF], accounting for
// the scrollbase / scrollshade registers.
static void cmd_screen(bool raw) {
    printf("+----------------------------------------------------------------+\n");
    for (int dispRow = 0; dispRow < SOL_ROWS; dispRow++) {
        int memRow = (dispRow + g_scrollBase - g_scrollShade) & 0xF;
        printf("|");
        for (int col = 0; col < SOL_COLS; col++) {
            byte ch = memimage[DISPLAY_RAM_BASE + memRow * SOL_COLS + col];
            byte base = ch & 0x7F;

            if (raw) {
                // In raw mode, show hex for non-printable chars
                if (base >= 0x20 && base <= 0x7E) {
                    if (ch & 0x80)
                        printf("[%c]", base);  // inverse
                    else
                        putchar(base);
                } else {
                    printf("\\x%02X", ch);
                }
            } else {
                // Simple mode: strip bit 7, show printable or '.'
                if (base >= 0x20 && base <= 0x7E)
                    putchar(base);
                else
                    putchar('.');
            }
        }
        printf("|\n");
    }
    printf("+----------------------------------------------------------------+\n");
    fflush(stdout);
}

static void cmd_type(const char *text) {
    for (int i = 0; text[i] != '\0'; i++) {
        byte ch = (byte)text[i];
        // Convert \n to CR for the Sol-20
        if (ch == '\n')
            ch = 0x0D;
        typeq_push(ch);
    }
}

static void cmd_key(const char *hexstr) {
    unsigned int code = 0;
    if (sscanf(hexstr, "%x", &code) == 1) {
        typeq_push((byte)(code & 0xFF));
    } else {
        fprintf(stderr, "ERR: bad hex in key command: %s\n", hexstr);
    }
}

static void cmd_load(const char *filename) {
    // Use the core's hexfile_read which handles both .ent and .hex
    int stat = hexfile_read((char *)filename, 1, memimage);
    if (stat == HFILE_OK) {
        printf("OK load %s\n", filename);
    } else {
        printf("ERR load %s (status %d)\n", filename, stat);
    }
    fflush(stdout);
}

static void cmd_exec(const char *addrstr) {
    unsigned int addr = 0;
    if (sscanf(addrstr, "%x", &addr) == 1) {
        // Set PC directly via the Z80 register structure
        Z80Regs.PC.W = (word)(addr & 0xFFFF);
        // Use proper API to enter RUNNING state
        Sys_DbgNotify(FORCERUN_KEY, 0);
        printf("OK exec %04X\n", addr & 0xFFFF);
    } else {
        printf("ERR bad address: %s\n", addrstr);
    }
    fflush(stdout);
}

static void cmd_peek(const char *addrstr) {
    unsigned int addr = 0;
    if (sscanf(addrstr, "%x", &addr) == 1) {
        byte val = memimage[addr & 0xFFFF];
        printf("%04X: %02X\n", addr & 0xFFFF, val);
    } else {
        printf("ERR bad address: %s\n", addrstr);
    }
    fflush(stdout);
}

static void cmd_peek_range(const char *args) {
    unsigned int addr = 0, len = 0;
    if (sscanf(args, "%x %x", &addr, &len) == 2) {
        for (unsigned int i = 0; i < len; i++) {
            if (i > 0 && (i % 16) == 0)
                printf("\n");
            if ((i % 16) == 0)
                printf("%04X:", (addr + i) & 0xFFFF);
            printf(" %02X", memimage[(addr + i) & 0xFFFF]);
        }
        printf("\n");
    } else {
        printf("ERR usage: peek_range <addr> <len>\n");
    }
    fflush(stdout);
}

static void cmd_poke(const char *args) {
    unsigned int addr = 0, val = 0;
    if (sscanf(args, "%x %x", &addr, &val) == 2) {
        memimage[addr & 0xFFFF] = (byte)(val & 0xFF);
        printf("OK poke %04X = %02X\n", addr & 0xFFFF, val & 0xFF);
    } else {
        printf("ERR usage: poke <addr> <val>\n");
    }
    fflush(stdout);
}

static void cmd_regs(void) {
    printf("A=%02X F=%02X B=%02X C=%02X D=%02X E=%02X H=%02X L=%02X\n",
           CPU_RegRead(CPU_REG_A), CPU_RegRead(CPU_REG_F),
           CPU_RegRead(CPU_REG_B), CPU_RegRead(CPU_REG_C),
           CPU_RegRead(CPU_REG_D), CPU_RegRead(CPU_REG_E),
           CPU_RegRead(CPU_REG_H), CPU_RegRead(CPU_REG_L));
    printf("PC=%04X SP=%04X\n",
           CPU_RegRead(CPU_REG_PC), CPU_RegRead(CPU_REG_SP));
    fflush(stdout);
}

static void cmd_status(void) {
    const char *state = "unknown";
    switch (simstate.runstate) {
        case 0: state = "RESET";   break;  // RESET
        case 1: state = "HALTED";  break;  // HALTED
        case 2: state = "RUNNING"; break;  // RUNNING
        case 3: state = "STEP";    break;  // STEP
        case 4: state = "STEPRUN"; break;  // STEPRUN
        case 5: state = "STEPI";   break;  // STEPI
    }
    printf("state=%s PC=%04X SP=%04X\n", state,
           CPU_RegRead(CPU_REG_PC), CPU_RegRead(CPU_REG_SP));
    fflush(stdout);
}

static void cmd_wait(const char *msstr) {
    int ms = atoi(msstr);
    if (ms > 0) {
        // Set a deadline.  UI_HandleMessages() will stop reading stdin
        // until this deadline passes, allowing the Z80 to keep running.
        g_waitUntil = get_ms() + (int32)ms;
    }
}

// Process a single command line.  Returns 1 if "quit" was issued.
static int process_command(char *line) {
    // Skip leading whitespace
    while (*line == ' ' || *line == '\t')
        line++;

    // Skip empty lines and comments
    if (line[0] == '\0' || line[0] == '#')
        return 0;

    if (strncmp(line, "quit", 4) == 0) {
        return 1;
    }
    else if (strncmp(line, "screen_raw", 10) == 0) {
        cmd_screen(true);
    }
    else if (strncmp(line, "screen", 6) == 0) {
        cmd_screen(false);
    }
    else if (strncmp(line, "type ", 5) == 0) {
        cmd_type(line + 5);
    }
    else if (strncmp(line, "key ", 4) == 0) {
        cmd_key(line + 4);
    }
    else if (strncmp(line, "load ", 5) == 0) {
        cmd_load(line + 5);
    }
    else if (strncmp(line, "exec ", 5) == 0) {
        cmd_exec(line + 5);
    }
    else if (strncmp(line, "peek_range ", 11) == 0) {
        cmd_peek_range(line + 11);
    }
    else if (strncmp(line, "peek ", 5) == 0) {
        cmd_peek(line + 5);
    }
    else if (strncmp(line, "poke ", 5) == 0) {
        cmd_poke(line + 5);
    }
    else if (strncmp(line, "regs", 4) == 0) {
        cmd_regs();
    }
    else if (strncmp(line, "status", 6) == 0) {
        cmd_status();
    }
    else if (strncmp(line, "wait ", 5) == 0) {
        cmd_wait(line + 5);
    }
    else if (strncmp(line, "reset", 5) == 0) {
        Sys_Reset(0);
        Sys_LoadDefaultROM();
        printf("OK reset\n");
        fflush(stdout);
    }
    else {
        fprintf(stderr, "ERR: unknown command: %s\n", line);
    }

    return 0;
}

// =====================================================================
// UI_* callback implementations (headless stubs + functional ones)
// =====================================================================

extern "C" {

// Called by the core's main loop every timeslice (~10ms).
// We check stdin for commands (non-blocking) and process them.
// When a "wait" command is active, we skip reading stdin until the
// deadline passes so that the Z80 keeps running.
int UI_HandleMessages(int *done) {
    char buf[1024];
    int had_event = 0;

    // If characters are queued from a "type" command, inject one per call.
    // Return 0 so the message-drain loop exits and the Z80 gets a full
    // timeslice (~10ms) to process the keypress before we inject the next.
    if (!typeq_empty()) {
        byte ch = typeq_pop();
        Sys_Keypress(ch);
        return 0;  // break out of the drain loop
    }

    // If we are in a "wait" period, check if the deadline has passed.
    if (g_waitUntil != 0) {
        if (get_ms() < g_waitUntil) {
            return 0;  // still waiting -- let the Z80 keep running
        }
        g_waitUntil = 0;  // wait is over
    }

    // Process all available lines from stdin
    while (read_stdin_line(buf, sizeof(buf))) {
        had_event = 1;
        if (process_command(buf)) {
            *done = 1;
            g_done = 1;
            return 0;
        }
        // If a wait or typeahead was just started, stop processing
        // more commands and return so the Z80 can run.
        if (g_waitUntil != 0 || !typeq_empty()) {
            return had_event;
        }
    }

    return had_event;
}

// Display callbacks -- no-ops in headless mode.
// We read memimage[] directly for screen dumps.
void UI_UpdateDisplay(int offset, byte data) {
    (void)offset; (void)data;
}

void UI_InvalidateScreen(void) {
    // no-op
}

int UI_OutFFTickle(void) {
    return 0;
}

void UI_UpdateScrollBase(int scrollshade, int scrollbase) {
    g_scrollShade = scrollshade;
    g_scrollBase  = scrollbase;
}

// Keyboard reset state -- always return 0 (not resetting)
int UI_KBResetState(void) {
    return 0;
}

// Audio -- discard all samples
void UI_CreateAudioSample(float v) {
    (void)v;
}

// Alerts and confirmations -- print to stderr
void UI_Alert(char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "ALERT: ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
}

int UI_DbgAlert(char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "DEBUG: ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    return DBGFLAG_IGNORE;
}

int UI_Confirm(char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "CONFIRM: ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    return 1;  // always "OK"
}

void UI_TimedNote(char *msg, int duration) {
    (void)duration;
    fprintf(stderr, "NOTE: %s\n", msg);
}

void UI_NoteSpeed(char *msg) {
    // Suppress speed reports in headless mode unless debugging
    (void)msg;
}

// Disk / tape notifications -- no-ops
void UI_DiskNotify(int unit, int state) {
    (void)unit; (void)state;
}

void UI_TapeNotify(int unit, int event, int param) {
    (void)unit; (void)event; (void)param;
}

// Debugger window -- no-ops
void UI_DbgWinLog(char *str, int bold) {
    (void)str; (void)bold;
}

int UI_DbgWinActive(void) {
    return 0;
}

void UI_DbgWin(DbgWinMsg_t msg, int arg) {
    (void)msg; (void)arg;
}


// =====================================================================
// Host functions (no SDL dependency)
// =====================================================================

int HostQueryTimebase(void) {
    // We use gettimeofday which gives microsecond precision.
    // Return 1000 to indicate our timer ticks in milliseconds.
    return 1000;
}

int32 HostGetRealTimeMS(void) {
    return get_ms();
}

int HostIsAbsolutePath(const char *name) {
    if (!name || !name[0]) return 0;
    return name[0] == '/';
}

char *HostExtractPath(const char *name) {
    static char buf[MAX_PATH];
    if (!name) { buf[0] = '\0'; return buf; }

    strncpy(buf, name, MAX_PATH - 1);
    buf[MAX_PATH - 1] = '\0';

    char *sep = strrchr(buf, '/');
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
            char *newname = (char *)malloc(newlen);
            if (newname) snprintf(newname, newlen, "%s/%s", cwd, name);
            return newname;
        }
        return strdup(name);
    }
}

char *HostUniqueFilename(const char *dir, const char *prefix) {
    static char buf[MAX_PATH];
    static int counter = 0;
    snprintf(buf, MAX_PATH, "%s/%s%04d.tmp",
             dir ? dir : ".", prefix ? prefix : "sol", counter++);
    return buf;
}

} // extern "C"


// =====================================================================
// main
// =====================================================================
int main(int argc, char *argv[]) {
    (void)argc; (void)argv;

    init_time();

    fprintf(stderr, "Solace 3.2 headless test harness\n");

    // Initialize and boot the emulator
    Sys_Init();
    Sys_Reset(0);            // cold boot
    Sys_LoadDefaultROM();    // load SOLOS ROM

    fprintf(stderr, "Emulator initialized. Reading commands from stdin.\n");
    fprintf(stderr, "Commands: type, key, screen, screen_raw, load, exec, reset,\n");
    fprintf(stderr, "          peek, peek_range, poke, regs, status, wait, quit\n");

    // Enter the core's main loop.  Sys_DoTimeSlicing() is blocking;
    // it calls UI_HandleMessages() every ~10ms timeslice, which is
    // where we check stdin for commands.
    Sys_DoTimeSlicing();

    fprintf(stderr, "Exiting.\n");
    return 0;
}
