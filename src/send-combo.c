// send-combo: post keyboard combos (e.g. ctrl+alt+shift+f1) with CGEventPost.
// MIT License. See LICENSE.
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define VERSION "0.1.0"
#define MAX_COMBOS 64
// Per combo: 5 modifiers down+up (10) + key down+up (2) + 4 held modifiers x left+right up (8) = 20.
#define MAX_EVENTS_PER_COMBO 20
#define MAX_EVENTS (MAX_COMBOS * MAX_EVENTS_PER_COMBO)

enum { M_CTRL = 1, M_ALT = 2, M_SHIFT = 4, M_CMD = 8, M_FN = 16 };

typedef struct { const char *name; const char *rname; int bit; CGKeyCode code; CGKeyCode rcode; CGEventFlags flag; } ModInfo;
// Canonical press order: ctrl, alt, shift, cmd, fn.
static const ModInfo MODS[] = {
    {"ctrl",  "rctrl",  M_CTRL,  kVK_Control,  kVK_RightControl, kCGEventFlagMaskControl},
    {"alt",   "ralt",   M_ALT,   kVK_Option,   kVK_RightOption,  kCGEventFlagMaskAlternate},
    {"shift", "rshift", M_SHIFT, kVK_Shift,    kVK_RightShift,   kCGEventFlagMaskShift},
    {"cmd",   "rcmd",   M_CMD,   kVK_Command,  kVK_RightCommand, kCGEventFlagMaskCommand},
    {"fn",    NULL,     M_FN,    kVK_Function, 0,                kCGEventFlagMaskSecondaryFn},
};
#define NMODS 5

typedef struct { const char *name; CGKeyCode code; } KeyInfo;
static const KeyInfo KEYS[] = {
    {"f1",kVK_F1},{"f2",kVK_F2},{"f3",kVK_F3},{"f4",kVK_F4},{"f5",kVK_F5},{"f6",kVK_F6},
    {"f7",kVK_F7},{"f8",kVK_F8},{"f9",kVK_F9},{"f10",kVK_F10},{"f11",kVK_F11},{"f12",kVK_F12},
    {"f13",kVK_F13},{"f14",kVK_F14},{"f15",kVK_F15},{"f16",kVK_F16},{"f17",kVK_F17},
    {"f18",kVK_F18},{"f19",kVK_F19},{"f20",kVK_F20},
    {"a",kVK_ANSI_A},{"b",kVK_ANSI_B},{"c",kVK_ANSI_C},{"d",kVK_ANSI_D},{"e",kVK_ANSI_E},
    {"f",kVK_ANSI_F},{"g",kVK_ANSI_G},{"h",kVK_ANSI_H},{"i",kVK_ANSI_I},{"j",kVK_ANSI_J},
    {"k",kVK_ANSI_K},{"l",kVK_ANSI_L},{"m",kVK_ANSI_M},{"n",kVK_ANSI_N},{"o",kVK_ANSI_O},
    {"p",kVK_ANSI_P},{"q",kVK_ANSI_Q},{"r",kVK_ANSI_R},{"s",kVK_ANSI_S},{"t",kVK_ANSI_T},
    {"u",kVK_ANSI_U},{"v",kVK_ANSI_V},{"w",kVK_ANSI_W},{"x",kVK_ANSI_X},{"y",kVK_ANSI_Y},
    {"z",kVK_ANSI_Z},
    {"0",kVK_ANSI_0},{"1",kVK_ANSI_1},{"2",kVK_ANSI_2},{"3",kVK_ANSI_3},{"4",kVK_ANSI_4},
    {"5",kVK_ANSI_5},{"6",kVK_ANSI_6},{"7",kVK_ANSI_7},{"8",kVK_ANSI_8},{"9",kVK_ANSI_9},
    {"return",kVK_Return},{"enter",kVK_Return},{"tab",kVK_Tab},{"space",kVK_Space},
    {"escape",kVK_Escape},{"esc",kVK_Escape},{"delete",kVK_Delete},{"backspace",kVK_Delete},
    {"forwarddelete",kVK_ForwardDelete},
    {"up",kVK_UpArrow},{"down",kVK_DownArrow},{"left",kVK_LeftArrow},{"right",kVK_RightArrow},
    {"home",kVK_Home},{"end",kVK_End},{"pageup",kVK_PageUp},{"pagedown",kVK_PageDown},
    {"minus",kVK_ANSI_Minus},{"equal",kVK_ANSI_Equal},
    {"leftbracket",kVK_ANSI_LeftBracket},{"rightbracket",kVK_ANSI_RightBracket},
    {"semicolon",kVK_ANSI_Semicolon},{"quote",kVK_ANSI_Quote},{"comma",kVK_ANSI_Comma},
    {"period",kVK_ANSI_Period},{"slash",kVK_ANSI_Slash},{"backslash",kVK_ANSI_Backslash},
    {"grave",kVK_ANSI_Grave},
};
#define NKEYS (sizeof KEYS / sizeof KEYS[0])

typedef struct { int mods; CGKeyCode key; int is_fkey; char key_name[16]; } Combo;
typedef struct { CGKeyCode code; int down; CGEventFlags flags; char label[24]; } Event;

static void lower(char *s) { for (; *s; s++) *s = (char)tolower((unsigned char)*s); }

static int mod_from_name(const char *t) {
    if (!strcmp(t, "ctrl") || !strcmp(t, "control")) return M_CTRL;
    if (!strcmp(t, "alt") || !strcmp(t, "opt") || !strcmp(t, "option")) return M_ALT;
    if (!strcmp(t, "shift")) return M_SHIFT;
    if (!strcmp(t, "cmd") || !strcmp(t, "command")) return M_CMD;
    if (!strcmp(t, "fn")) return M_FN;
    return 0;
}

// Parse "ctrl+alt+f1". Returns 0 on success, -1 on error (message printed).
// Errors: empty token ("ctrl+", "+a", "a++b"), unknown token, repeated modifier,
// missing key, more than one key.
static int parse_combo(const char *in, Combo *c) {
    char buf[256];
    if (strlen(in) >= sizeof buf) { fprintf(stderr, "send-combo: combo too long: %s\n", in); return -1; }
    strcpy(buf, in); lower(buf);
    memset(c, 0, sizeof *c);
    int have_key = 0;
    char *p = buf;
    for (;;) {
        char *plus = strchr(p, '+');
        if (plus) *plus = 0;
        if (!*p) { fprintf(stderr, "send-combo: empty token in combo '%s'\n", in); return -1; }
        int m = mod_from_name(p);
        if (m) {
            if (c->mods & m) { fprintf(stderr, "send-combo: repeated modifier '%s' in combo '%s'\n", p, in); return -1; }
            c->mods |= m;
        } else {
            const KeyInfo *k = NULL;
            for (size_t i = 0; i < NKEYS; i++) if (!strcmp(KEYS[i].name, p)) { k = &KEYS[i]; break; }
            if (!k) { fprintf(stderr, "send-combo: unknown key or modifier '%s' in combo '%s'\n", p, in); return -1; }
            if (have_key) { fprintf(stderr, "send-combo: more than one key in combo '%s'\n", in); return -1; }
            have_key = 1; c->key = k->code;
            c->is_fkey = (p[0] == 'f' && isdigit((unsigned char)p[1]));
            snprintf(c->key_name, sizeof c->key_name, "%s", p);
        }
        if (!plus) break;
        p = plus + 1;
    }
    if (!have_key) { fprintf(stderr, "send-combo: no key in combo '%s'\n", in); return -1; }
    return 0;
}

static void flags_str(CGEventFlags f, char *out, size_t n) {
    out[0] = 0; int first = 1;
    for (int i = 0; i < NMODS; i++) if (f & MODS[i].flag) {
        size_t l = strlen(out);
        snprintf(out + l, n - l, "%s%s", first ? "" : ",", MODS[i].name); first = 0;
    }
    if (first) snprintf(out, n, "none");
}

static int nev;
static Event ev[MAX_EVENTS + 8];
static void add(CGKeyCode code, int down, CGEventFlags flags, const char *label) {
    // Cannot overflow: combos are capped at MAX_COMBOS and each emits <= MAX_EVENTS_PER_COMBO events.
    if (nev >= MAX_EVENTS) { fprintf(stderr, "send-combo: internal error: event buffer full\n"); exit(2); }
    ev[nev].code = code; ev[nev].down = down; ev[nev].flags = flags;
    snprintf(ev[nev].label, sizeof ev[nev].label, "%s", label); nev++;
}

// Build events for one combo. held = mask of physically held M_* bits to lift (0 for none).
static void build(const Combo *c, int held) {
    CGEventFlags cur = 0;
    for (int i = 0; i < NMODS; i++) if (held & MODS[i].bit) cur |= MODS[i].flag;
    int lifted = 0;
    int to_lift = held & ~c->mods;
    #define LIFT_ALL() do { \
        if (!lifted) { lifted = 1; \
            for (int j = 0; j < NMODS; j++) if (to_lift & MODS[j].bit) { \
                cur &= ~MODS[j].flag; char l[24]; snprintf(l, sizeof l, "%s(held)", MODS[j].name); \
                add(MODS[j].code, 0, cur, l); \
                snprintf(l, sizeof l, "%s(held)", MODS[j].rname); \
                add(MODS[j].rcode, 0, cur, l); } } } while (0)
    int pressed_any = 0;
    for (int i = 0; i < NMODS; i++) if (c->mods & MODS[i].bit) {
        cur |= MODS[i].flag; add(MODS[i].code, 1, cur, MODS[i].name);
        pressed_any = 1; LIFT_ALL();
    }
    if (!pressed_any) LIFT_ALL();
    CGEventFlags kf = cur | (c->is_fkey ? kCGEventFlagMaskSecondaryFn : 0);
    add(c->key, 1, kf, c->key_name);
    add(c->key, 0, kf, c->key_name);
    for (int i = NMODS - 1; i >= 0; i--) if (c->mods & MODS[i].bit) {
        cur &= ~MODS[i].flag; add(MODS[i].code, 0, cur, MODS[i].name);
    }
}

static void usage(FILE *o) {
    fputs("Usage: send-combo [options] <combo> [<combo> ...]\n\n"
          "Post key combos (e.g. ctrl+alt+shift+f1, cmd+shift+4, f5) with CGEventPost.\n\n"
          "Modifiers: ctrl|control, alt|opt|option, shift, cmd|command, fn\n"
          "Keys:      f1-f20, a-z, 0-9, return|enter, tab, space, escape|esc,\n"
          "           delete|backspace, forwarddelete, up, down, left, right, home, end,\n"
          "           pageup, pagedown, minus, equal, leftbracket, rightbracket, semicolon,\n"
          "           quote, comma, period, slash, backslash, grave\n\n"
          "Options:\n"
          "  --delay-ms N        delay between events (default 8)\n"
          "  --keep-held         do not lift physically held modifiers (default: lift)\n"
          "  --log FILE          append one line per run (time, combos, trusted, result)\n"
          "  --dry-run           print the event sequence, post nothing, no permission needed\n"
          "  --assume-held LIST  with --dry-run: pretend these are held, e.g. cmd,shift\n"
          "  --help, --version\n\n"
          "Exit codes: 0 ok, 1 Accessibility not granted, 2 usage/parse error\n", o);
}

static void write_log(const char *path, const char **cargs, int n, int trusted, const char *result) {
    if (!path) return;
    FILE *f = fopen(path, "a");
    if (!f) { fprintf(stderr, "send-combo: warning: cannot open log file '%s'\n", path); return; }
    char ts[32]; time_t t = time(NULL); struct tm tmv; localtime_r(&t, &tmv);
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S%z", &tmv);
    fprintf(f, "%s combos=", ts);
    for (int i = 0; i < n; i++) {
        if (i) fputc(' ', f);
        for (const char *q = cargs[i]; *q; q++) fputc(((unsigned char)*q < 0x20 || *q == 0x7f) ? '?' : *q, f);
    }
    fprintf(f, " trusted=%d result=%s\n", trusted, result);
    fclose(f);
}

int main(int argc, char **argv) {
    int delay_ms = 8, keep_held = 0, dry = 0, assume = 0;
    const char *logpath = NULL;
    Combo combos[MAX_COMBOS]; int ncombos = 0;
    const char *combo_args[MAX_COMBOS];

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(stdout); return 0; }
        else if (!strcmp(a, "--version")) { puts("send-combo " VERSION); return 0; }
        else if (!strcmp(a, "--keep-held")) keep_held = 1;
        else if (!strcmp(a, "--dry-run")) dry = 1;
        else if (!strcmp(a, "--delay-ms") || !strcmp(a, "--log") || !strcmp(a, "--assume-held")) {
            if (i + 1 >= argc) { fprintf(stderr, "send-combo: %s needs a value\n", a); return 2; }
            const char *v = argv[++i];
            if (!strcmp(a, "--delay-ms")) {
                char *e; long n = strtol(v, &e, 10);
                if (*e || n < 0 || n > 10000) { fprintf(stderr, "send-combo: bad --delay-ms '%s'\n", v); return 2; }
                delay_ms = (int)n;
            } else if (!strcmp(a, "--log")) logpath = v;
            else {
                char b[128];
                if (strlen(v) >= sizeof b) { fprintf(stderr, "send-combo: --assume-held value too long\n"); return 2; }
                strcpy(b, v); lower(b);
                for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) {
                    int m = mod_from_name(t);
                    if (!m || m == M_FN) { fprintf(stderr, "send-combo: bad --assume-held modifier '%s' (use ctrl,alt,shift,cmd)\n", t); return 2; }
                    assume |= m;
                }
            }
        }
        else if (a[0] == '-' && a[1] == '-') { fprintf(stderr, "send-combo: unknown option '%s'\n", a); usage(stderr); return 2; }
        else {
            if (ncombos >= MAX_COMBOS) { fprintf(stderr, "send-combo: too many combos (max %d)\n", MAX_COMBOS); return 2; }
            combo_args[ncombos] = a;
            if (parse_combo(a, &combos[ncombos]) < 0) return 2;
            ncombos++;
        }
    }
    if (assume && !dry) { fprintf(stderr, "send-combo: --assume-held requires --dry-run\n"); return 2; }
    if (!ncombos) { usage(stderr); return 2; }

    int trusted = 1;
    if (!dry) {
        const void *k[] = {kAXTrustedCheckOptionPrompt}, *v[] = {kCFBooleanTrue};
        CFDictionaryRef opt = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        trusted = AXIsProcessTrustedWithOptions(opt) ? 1 : 0;
        CFRelease(opt);
        if (!trusted) {
            write_log(logpath, combo_args, ncombos, 0, "not-trusted");
            fputs("send-combo: Accessibility permission is not granted, so macOS would silently drop the events.\n"
                  "Allow the process that launches send-combo in System Settings > Privacy & Security > Accessibility\n"
                  "(from Karabiner-Elements this is karabiner_console_user_server), then run again.\n", stderr);
            return 1;
        }
    }

    int held = 0;
    if (dry) held = assume;
    else if (!keep_held) {
        CGEventFlags f = CGEventSourceFlagsState(kCGEventSourceStateHIDSystemState);
        for (int i = 0; i < 4; i++) if (f & MODS[i].flag) held |= MODS[i].bit;
    }
    if (keep_held) held = 0;

    for (int i = 0; i < ncombos; i++) build(&combos[i], i == 0 ? held : 0);

    CGEventSourceRef src = dry ? NULL : CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    if (!dry && !src) {
        fputs("send-combo: could not create event source; nothing was posted\n", stderr);
        write_log(logpath, combo_args, ncombos, trusted, "error-no-event-source");
        return 1;
    }
    for (int i = 0; i < nev; i++) {
        if (dry) {
            char fs[64]; flags_str(ev[i].flags, fs, sizeof fs);
            printf("%s %s flags=%s\n", ev[i].down ? "down" : "up", ev[i].label, fs);
        } else {
            CGEventRef e = CGEventCreateKeyboardEvent(src, ev[i].code, ev[i].down);
            if (!e) {
                fputs("send-combo: could not create key event; releasing modifiers\n", stderr);
                for (int j = NMODS - 1; j >= 0; j--) {
                    CGEventRef r = CGEventCreateKeyboardEvent(src, MODS[j].code, false);
                    if (!r) continue;
                    CGEventSetFlags(r, 0); CGEventPost(kCGHIDEventTap, r); CFRelease(r);
                    usleep((useconds_t)delay_ms * 1000);
                }
                write_log(logpath, combo_args, ncombos, trusted, "error-event-create");
                CFRelease(src);
                return 1;
            }
            CGEventSetFlags(e, ev[i].flags);
            CGEventPost(kCGHIDEventTap, e);
            CFRelease(e);
            usleep((useconds_t)delay_ms * 1000);
        }
    }
    if (src) CFRelease(src);
    if (!dry) write_log(logpath, combo_args, ncombos, trusted, "ok");
    return 0;
}
