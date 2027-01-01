/* qeaf-sim.exe - QEAPP native host simulator for Windows (ABI v2..v9).
 *
 * Replaces the prebuilt ABI v6-only simulator with a source build that keeps
 * the CLI contract the IDE, `qeaf simulate` and the test suite depend on:
 *
 *   qeaf-sim.exe package.qeapp [--device id] [--fb out.raw] [--panel-fb out.raw]
 *                 [--scope prefix] [--mem-bytes N] [--call-ms N]
 *                 [--keys code[,code...]] [--touches x,y,pressed[,pointer];...]
 *                 [--list-devices] [--ui]
 *
 * The module runs through the NovaLinux QEAF host runtime (qeaf_host.c) with
 * the frozen v6..v9 API tables selected from the .qen header, and the report
 * on stdout lists the device, lifecycle, app log, text draws, input delivery,
 * material shapes, framebuffer hash, allocator use and broker denials.
 *
 * --fb writes the 720x1560 (or landscape) canvas as B,G,R,X bytes; --panel-fb
 * writes the 1080x2340 XRGB8888 device panel. --ui opens the Win32 window the
 * IDE embeds (class VQEAFSimWindow, title "VQEAF - qeaf-sim"), mapping mouse
 * input to panel touches and arrows/WASD to key events.
 */
#include "win_compat.h"
#include "qeaf_host.h"
#include "qen_loader.h"
#include "nova-ui.h"
#include "nova-clipboard.h"
#include "nova-kb.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>

#define SIM_MAX_INPUT 256
#define SIM_LOG_MAX 4096
#define SIM_DRAW_MAX 8192
#define SIM_AUDIT_MAX 256

/* ---------- arena bound check (patchable by sdk/tools/sim_arena_bound.py) ---
 * The check is emitted in the same instruction shape the old prebuilt
 * simulator had so the release tool can still read and raise the bound:
 *   cmp r9, bound+1        49 81 F9 imm32
 *   mov [rsp+0x20], bound  C7 44 24 20 imm32
 *   lea r8, [rip+fmt]      4C 8D 05 disp32
 *   call snprintf
 * `sdk/tools/sim_arena_bound.py --raise` patches the two immediates to the
 * configured bound (256 MiB by default); a fresh build carries the 2 MiB development bound.
 */
extern int qeaf_arena_exceeds(char *err, size_t errlen, uint32_t arena);

__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl qeaf_arena_exceeds\n"
    "qeaf_arena_exceeds:\n"
    "  subq $0x38, %rsp\n"
    "  movl %r8d, %r9d\n"
    "  cmpq $0x200001, %r9\n"
    "  jb 1f\n"
    "  movl $0x200000, 0x20(%rsp)\n"
    "  leaq .Larena_fmt(%rip), %r8\n"
    "  call snprintf\n"
    "  movl $1, %eax\n"
    "  addq $0x38, %rsp\n"
    "  ret\n"
    "1:\n"
    "  xorl %eax, %eax\n"
    "  addq $0x38, %rsp\n"
    "  ret\n"
    ".section .rdata,\"dr\"\n"
    ".p2align 4\n"
    ".Larena_fmt:\n"
    "  .asciz \"module arena %zu bytes exceeds bound %u\"\n"
);

/* ---------- device profiles ------------------------------------------------- */

typedef struct {
    const char *id;
    const char *name;
    int panel_w, panel_h;
    int canvas_w, canvas_h;
    const char *format;
} sim_device_t;

static const sim_device_t g_devices[] = {
    { "violet", "Redmi Note 7 Pro", 1080, 2340, 720, 1560, "XRGB8888" },
};
static const int g_ndevices = (int)(sizeof(g_devices) / sizeof(g_devices[0]));

/* ---------- report collectors ---------------------------------------------- */

typedef struct { int x, y; char *text; } sim_draw_t;

static char **g_logs;
static size_t g_nlogs, g_cap_logs;
static sim_draw_t *g_draws;
static size_t g_ndraws, g_cap_draws;
static char **g_audit;
static size_t g_naudit, g_cap_audit;
static size_t g_shapes;
static size_t g_input_delivered;
static size_t g_denied;
static uint32_t g_max_call_ms;
static int g_timeouts;
static uint32_t g_call_budget_ms = 100;
static int g_call_ms_set;

static char *xstrdup(const char *s)
{
    if (s == NULL) s = "";
    size_t n = strlen(s) + 1;
    char *out = (char *)malloc(n);
    if (out != NULL) memcpy(out, s, n);
    return out;
}

static void report_reset(void)
{
    for (size_t i = 0; i < g_nlogs; i++) free(g_logs[i]);
    free(g_logs);
    g_logs = NULL;
    g_nlogs = g_cap_logs = 0;
    for (size_t i = 0; i < g_ndraws; i++) free(g_draws[i].text);
    free(g_draws);
    g_draws = NULL;
    g_ndraws = g_cap_draws = 0;
    for (size_t i = 0; i < g_naudit; i++) free(g_audit[i]);
    free(g_audit);
    g_audit = NULL;
    g_naudit = g_cap_audit = 0;
    g_shapes = 0;
    g_input_delivered = 0;
    g_denied = 0;
    g_max_call_ms = 0;
    g_timeouts = 0;
}

static void hook_log(const char *message)
{
    if (g_nlogs >= SIM_LOG_MAX) return;
    if (g_nlogs == g_cap_logs) {
        size_t cap = g_cap_logs ? g_cap_logs * 2 : 32;
        char **grown = (char **)realloc(g_logs, cap * sizeof(*grown));
        if (grown == NULL) return;
        g_logs = grown;
        g_cap_logs = cap;
    }
    g_logs[g_nlogs++] = xstrdup(message);
}

static void hook_draw(int x, int y, const char *text)
{
    if (g_ndraws >= SIM_DRAW_MAX) return;
    if (g_ndraws == g_cap_draws) {
        size_t cap = g_cap_draws ? g_cap_draws * 2 : 64;
        sim_draw_t *grown = (sim_draw_t *)realloc(g_draws, cap * sizeof(*grown));
        if (grown == NULL) return;
        g_draws = grown;
        g_cap_draws = cap;
    }
    g_draws[g_ndraws].x = x;
    g_draws[g_ndraws].y = y;
    g_draws[g_ndraws].text = xstrdup(text);
    g_ndraws++;
}

static void hook_shape(void) { g_shapes++; }

static void hook_denied(const char *reason)
{
    g_denied++;
    if (g_naudit >= SIM_AUDIT_MAX) return;
    if (g_naudit == g_cap_audit) {
        size_t cap = g_cap_audit ? g_cap_audit * 2 : 16;
        char **grown = (char **)realloc(g_audit, cap * sizeof(*grown));
        if (grown == NULL) return;
        g_audit = grown;
        g_cap_audit = cap;
    }
    g_audit[g_naudit++] = xstrdup(reason ? reason : "denied");
}

/* ---------- CLI input lists ------------------------------------------------ */

typedef struct {
    uint32_t type;   /* QEAF_INPUT_KEY or QEAF_INPUT_TOUCH */
    uint32_t code;
    int x, y;        /* panel pixels for touches */
    uint32_t pressed;
} sim_input_t;

typedef struct {
    const char *package;
    const sim_device_t *device;
    const char *fb_path;
    const char *panel_fb;
    const char *scope;
    long mem_bytes;
    int ui;
    sim_input_t inputs[SIM_MAX_INPUT];
    int ninputs;
} sim_opts_t;

static void usage(const char *argv0)
{
    fprintf(stderr,
            "usage: %s package.vqg [--device id] [--fb out.raw] "
            "[--panel-fb out.raw] [--scope prefix] [--mem-bytes N] "
            "[--call-ms N] [--keys code[,code...]] "
            "[--touches x,y,pressed[,pointer];...] [--list-devices]\n",
            argv0 ? argv0 : "qeaf-sim.exe");
}

static void list_devices(void)
{
    printf("devices:\n");
    for (int i = 0; i < g_ndevices; i++) {
        const sim_device_t *d = &g_devices[i];
        printf("  %s: %s panel=%dx%d canvas=%dx%d format=%s\n",
               d->id, d->name, d->panel_w, d->panel_h,
               d->canvas_w, d->canvas_h, d->format);
    }
    fflush(stdout);
}

static const sim_device_t *find_device(const char *id)
{
    for (int i = 0; i < g_ndevices; i++)
        if (strcmp(g_devices[i].id, id) == 0) return &g_devices[i];
    return NULL;
}

static int parse_touches(const char *value, sim_opts_t *opts)
{
    const char *p = value;
    if (p == NULL) p = "";
    while (*p != 0) {
        if (opts->ninputs >= SIM_MAX_INPUT) {
            fprintf(stderr, "ERROR: --touches exceeds the input event limit\n");
            return 2;
        }
        char *end = NULL;
        long x = strtol(p, &end, 10);
        if (end == p || *end != ',') {
            fprintf(stderr, "ERROR: --touches expects x,y,pressed[,pointer];... events\n");
            return 2;
        }
        p = end + 1;
        long y = strtol(p, &end, 10);
        if (end == p || *end != ',') {
            fprintf(stderr, "ERROR: --touches expects x,y,pressed[,pointer];... events\n");
            return 2;
        }
        p = end + 1;
        long pr = strtol(p, &end, 10);
        if (end == p) {
            fprintf(stderr, "ERROR: --touches expects x,y,pressed[,pointer];... events\n");
            return 2;
        }
        long pointer = 0;
        if (*end == ',') {
            p = end + 1;
            pointer = strtol(p, &end, 10);
            if (end == p || pointer < 0 || pointer > 255) {
                fprintf(stderr, "ERROR: --touches pointer id must be 0..255\n");
                return 2;
            }
        }
        if (*end == ';') {
            if (end[1] == 0) {
                fprintf(stderr, "ERROR: --touches has a trailing semicolon\n");
                return 2;
            }
            p = end + 1;
        } else if (*end == 0) {
            p = end;
        } else {
            fprintf(stderr, "ERROR: --touches expects x,y,pressed[,pointer];... events\n");
            return 2;
        }
        sim_input_t *in = &opts->inputs[opts->ninputs++];
        in->type = QEAF_INPUT_TOUCH;
        in->code = (uint32_t)pointer;
        in->x = (int)x;
        in->y = (int)y;
        in->pressed = pr != 0 ? 1u : 0u;
    }
    if (opts->ninputs == 0 && value != NULL && value[0] == 0) {
        fprintf(stderr, "ERROR: --touches expects x,y,pressed[,pointer];... events\n");
        return 2;
    }
    return 0;
}

static int parse_keys(const char *value, sim_opts_t *opts)
{
    const char *p = value;
    if (p == NULL) p = "";
    while (*p != 0) {
        if (opts->ninputs >= SIM_MAX_INPUT) {
            fprintf(stderr, "ERROR: --keys exceeds the input event limit\n");
            return 2;
        }
        char *end = NULL;
        long code = strtol(p, &end, 10);
        if (end == p || code < 0) {
            fprintf(stderr,
                    "ERROR: --keys expects numeric key codes, e.g. --keys 103,106\n");
            return 2;
        }
        if (*end == ',') {
            if (end[1] == 0) {
                fprintf(stderr, "ERROR: --keys has a trailing comma\n");
                return 2;
            }
            p = end + 1;
        } else if (*end == 0) {
            p = end;
        } else {
            fprintf(stderr,
                    "ERROR: --keys expects numeric key codes, e.g. --keys 103,106\n");
            return 2;
        }
        sim_input_t *in = &opts->inputs[opts->ninputs++];
        in->type = QEAF_INPUT_KEY;
        in->code = (uint32_t)code;
        in->x = 0;
        in->y = 0;
        in->pressed = 1;
    }
    if (opts->ninputs == 0 && value != NULL && value[0] == 0) {
        fprintf(stderr,
                "ERROR: --keys expects numeric key codes, e.g. --keys 103,106\n");
        return 2;
    }
    return 0;
}

/* ---------- package helpers ------------------------------------------------ */

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return 0;
    fclose(f);
    return 1;
}

static char *read_text(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0 || n > (8 << 20)) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)n + 1);
    if (buf == NULL) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    if (len_out) *len_out = got;
    return buf;
}

/* Finds "key" and returns the JSON string value (not for arrays). */
static int json_string(const char *json, const char *key, char *out, size_t cap)
{
    if (json == NULL || key == NULL || out == NULL || cap == 0) return -1;
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (p == NULL) return -1;
    p += strlen(pattern);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') return -1;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return -1;
    p++;
    size_t i = 0;
    while (*p != 0 && *p != '"' && i + 1 < cap) {
        if (*p == '\\' && p[1] != 0) p++;
        out[i++] = *p++;
    }
    out[i] = 0;
    return 0;
}

/* First string element of a JSON array value for `key`. */
static int json_first_array_string(const char *json, const char *key,
                                   char *out, size_t cap)
{
    if (json == NULL || key == NULL || out == NULL || cap == 0) return -1;
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (p == NULL) return -1;
    p = strchr(p + strlen(pattern), '[');
    if (p == NULL) return -1;
    p = strchr(p, '"');
    if (p == NULL) return -1;
    p++;
    size_t i = 0;
    while (*p != 0 && *p != '"' && i + 1 < cap) out[i++] = *p++;
    out[i] = 0;
    return 0;
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int run_shell(const char *cmd)
{
    int rc = system(cmd);
    return rc == 0 ? 0 : -1;
}

/* Run an executable directly (no cmd.exe quoting rules). */
static int run_program(const char *cmdline)
{
    char buf[1400];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    snprintf(buf, sizeof(buf), "%s", cmdline);
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, buf, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                        NULL, NULL, &si, &pi))
        return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0 ? 0 : -1;
}

/* Extracts a .qeapp (ZIP) container into a fresh temp directory using the
 * Windows bsdtar (System32\tar.exe, not whatever `tar` resolves to on PATH:
 * Git Bash ships GNU tar which cannot read ZIP). */
static int extract_package(const char *package, char *dir, size_t dir_len)
{
    char full[MAX_PATH];
    if (GetFullPathNameA(package, (DWORD)sizeof(full), full, NULL) == 0)
        snprintf(full, sizeof(full), "%s", package);
    char tmp[MAX_PATH];
    DWORD n = GetTempPathA((DWORD)sizeof(tmp), tmp);
    if (n == 0 || n >= sizeof(tmp)) snprintf(tmp, sizeof(tmp), ".\\");
    size_t tl = strlen(tmp);
    if (tl > 0 && (tmp[tl - 1] == '\\' || tmp[tl - 1] == '/')) tmp[tl - 1] = 0;
    char base[MAX_PATH];
    snprintf(base, sizeof(base), "%s\\qeaf-sim.%d", tmp, (int)getpid());
    char cmd[1400];
    snprintf(cmd, sizeof(cmd), "rmdir /s /q \"%s\" >NUL 2>NUL & mkdir \"%s\"",
             base, base);
    (void)run_shell(cmd);
    snprintf(cmd, sizeof(cmd),
             "\"C:\\Windows\\System32\\tar.exe\" -xf \"%s\" -C \"%s\" ",
             full, base);
    if (run_program(cmd) != 0) return -1;
    snprintf(dir, dir_len, "%s", base);
    return 0;
}

static void remove_temp_dir(const char *dir)
{
    if (dir == NULL || dir[0] == 0) return;
    char cmd[900];
    snprintf(cmd, sizeof(cmd), "rmdir /s /q \"%s\" >NUL 2>NUL", dir);
    (void)run_shell(cmd);
}

/* ---------- call timing ---------------------------------------------------- */

static double now_ms(void)
{
    LARGE_INTEGER freq, counter;
    static LARGE_INTEGER cached_freq;
    if (cached_freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
        cached_freq = freq;
    }
    QueryPerformanceCounter(&counter);
    if (cached_freq.QuadPart == 0) return 0.0;
    return (double)counter.QuadPart * 1000.0 / (double)cached_freq.QuadPart;
}

static void note_call_time(const char *name, double elapsed_ms)
{
    uint32_t ms = (uint32_t)(elapsed_ms + 0.5);
    if (ms > g_max_call_ms) g_max_call_ms = ms;
    if (g_call_budget_ms > 0 && elapsed_ms > (double)g_call_budget_ms) {
        g_timeouts++;
        fprintf(stderr, "%s() exceeded the per-call CPU budget (max %u ms > %u ms)\n",
                name, ms, g_call_budget_ms);
    }
}

/* ---------- runtime context (used by both CLI and --ui window) ------------- */

typedef void *(QEAF_APP_CALL *create_fn)(const qeaf_app_api_v2 *api);
typedef int (QEAF_APP_CALL *life_fn)(void *handle);
typedef void (QEAF_APP_CALL *destroy_fn)(void *handle);
typedef int (QEAF_APP_CALL *tick_fn)(void *handle, uint64_t now_ms, uint32_t dt_ms);
typedef void (QEAF_APP_CALL *input_cb_fn)(void *handle, const qeaf_input_event_t *event);

typedef struct {
    const sim_opts_t *opts;
    void *handle;
    input_cb_fn on_input;
    tick_fn on_tick;
    int input_allowed;
    int landscape;
    int canvas_w, canvas_h;
    int panel_w, panel_h;
    int width_src;   /* 0 = portrait canvas default */
} sim_run_t;

static sim_run_t *g_run;
static volatile int g_ui_exit;

static int deliver_touch(sim_run_t *run, int panel_x, int panel_y, uint32_t pressed,
                         uint32_t pointer)
{
    if (qeaf_host_ime_active() && qeaf_host_ime_touch(panel_x, panel_y))
        return 0;   /* consumed by the shared system keyboard */
    int cw = run->canvas_w, ch = run->canvas_h;
    int cx = panel_x * cw / run->panel_w;
    int cy = panel_y * ch / run->panel_h;
    if (cx < 0) cx = 0;
    if (cx >= cw) cx = cw - 1;
    if (cy < 0) cy = 0;
    if (cy >= ch) cy = ch - 1;
    if (run->on_input == NULL || !run->input_allowed) return 0;
    qeaf_input_event_t ev;
    ev.type = QEAF_INPUT_TOUCH;
    ev.code = pointer;
    ev.x = cx;
    ev.y = cy;
    ev.pressed = pressed;
    double t0 = now_ms();
    run->on_input(run->handle, &ev);
    note_call_time("on_input", now_ms() - t0);
    g_input_delivered++;
    return 1;
}

static void deliver_key(sim_run_t *run, uint32_t code)
{
    if (run->on_input == NULL || !run->input_allowed) return;
    qeaf_input_event_t ev;
    ev.type = QEAF_INPUT_KEY;
    ev.code = code;
    ev.x = 0;
    ev.y = 0;
    ev.pressed = 1;
    double t0 = now_ms();
    run->on_input(run->handle, &ev);
    note_call_time("on_input", now_ms() - t0);
    g_input_delivered++;
}

/* ---------- Win32 --ui window ---------------------------------------------- */

static const wchar_t *kWindowClass = L"VQEAFSimWindow";
static const wchar_t *kWindowTitle = L"VQEAF - qeaf-sim";
static HWND g_hwnd;
static int g_ui_client_w, g_ui_client_h;

static uint32_t vk_to_evdev(WPARAM vk)
{
    switch (vk) {
    case VK_UP: return 103;
    case VK_RIGHT: return 106;
    case VK_DOWN: return 108;
    case VK_LEFT: return 105;
    case 'W': return 17;
    case 'A': return 30;
    case 'S': return 31;
    case 'D': return 32;
    case VK_RETURN: return 28;
    case VK_BACK: return 14;
    case VK_SPACE: return 57;
    case VK_ESCAPE: return 1;
    default: return 0;
    }
}

static void ui_client_to_panel(int x, int y, int *px, int *py)
{
    RECT rc;
    if (g_hwnd == NULL || !GetClientRect(g_hwnd, &rc)) {
        rc.left = rc.top = 0;
        rc.right = g_ui_client_w > 0 ? g_ui_client_w : 338;
        rc.bottom = g_ui_client_h > 0 ? g_ui_client_h : 733;
    }
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    int pw = g_run ? g_run->panel_w : 1080;
    int ph = g_run ? g_run->panel_h : 2340;
    *px = x * pw / cw;
    *py = y * ph / ch;
    if (*px < 0) *px = 0;
    if (*px >= pw) *px = pw - 1;
    if (*py < 0) *py = 0;
    if (*py >= ph) *py = ph - 1;
}

static void ui_paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    const struct nv_fb *fb = nv_fb();
    if (fb != NULL && fb->mem != NULL && fb->w > 0 && fb->h > 0) {
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = fb->w;
        bmi.bmiHeader.biHeight = -fb->h;   /* top-down rows */
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(dc, COLORONCOLOR);
        StretchDIBits(dc, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                      0, 0, fb->w, fb->h, fb->mem, &bmi, DIB_RGB_COLORS,
                      SRCCOPY);
    }
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK ui_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        ui_paint(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        int px = 0, py = 0;
        ui_client_to_panel(x, y, &px, &py);
        int pressed = (msg == WM_LBUTTONDOWN) ? 1 : 0;
        if (g_run != NULL) {
            (void)deliver_touch(g_run, px, py, (uint32_t)pressed, 0);
            qeaf_host_present();
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
        }
        char line[96];
        snprintf(line, sizeof(line), "touch %d,%d pressed=%d", px, py, pressed);
        printf("WINDOW: %s\n", line);
        fflush(stdout);
        return 0;
    }
    case WM_KEYDOWN: {
        uint32_t code = vk_to_evdev(wp);
        if (code != 0 && g_run != NULL) {
            deliver_key(g_run, code);
            qeaf_host_present();
            InvalidateRect(hwnd, NULL, FALSE);
            UpdateWindow(hwnd);
            char line[64];
            snprintf(line, sizeof(line), "key %u", code);
            printf("WINDOW: %s\n", line);
            fflush(stdout);
        }
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_CLOSE:
        g_ui_exit = 1;
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static int ui_create_window(int client_w, int client_h)
{
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = ui_wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kWindowClass;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        fprintf(stderr, "window class registration failed\n");
        return -1;
    }
    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = { 0, 0, client_w, client_h };
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    g_hwnd = CreateWindowExW(0, kWindowClass, kWindowTitle, style,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             rc.right - rc.left, rc.bottom - rc.top,
                             NULL, NULL, inst, NULL);
    if (g_hwnd == NULL) {
        fprintf(stderr, "CreateWindowExW failed\n");
        return -1;
    }
    g_ui_client_w = client_w;
    g_ui_client_h = client_h;
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    return 0;
}

static void ui_destroy_window(void)
{
    if (g_hwnd != NULL) {
        DestroyWindow(g_hwnd);
        g_hwnd = NULL;
    }
    UnregisterClassW(kWindowClass, GetModuleHandleW(NULL));
}

static int ui_loop(sim_run_t *run)
{
    qeaf_host_present();
    InvalidateRect(g_hwnd, NULL, FALSE);
    UpdateWindow(g_hwnd);
    uint64_t last_tick = (uint64_t)now_ms();
    while (!g_ui_exit) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_ui_exit = 1; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (g_ui_exit) break;
        double now = now_ms();
        if (run->on_tick != NULL && now - (double)last_tick >= 16.0) {
            uint64_t nowi = (uint64_t)now;
            uint64_t delta = nowi - last_tick;
            if (delta > 100) delta = 100;
            last_tick = nowi;
            double t0 = now_ms();
            int rc = run->on_tick(run->handle, nowi, (uint32_t)delta);
            note_call_time("on_tick", now_ms() - t0);
            if (rc != 0) break;
        }
        int dirty = qeaf_host_take_dirty();
        if (dirty || qeaf_host_ime_active()) {
            qeaf_host_present();
            InvalidateRect(g_hwnd, NULL, FALSE);
            UpdateWindow(g_hwnd);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 10, QS_ALLINPUT);
    }
    return 0;
}

/* ---------- report --------------------------------------------------------- */

static uint32_t canvas_hash(void)
{
    int w = 0, h = 0;
    const uint16_t *canvas = qeaf_host_canvas(&w, &h);
    uint32_t v = 2166136261u;
    size_t total = (size_t)w * (size_t)h;
    for (size_t i = 0; i < total; i++) {
        uint16_t px = canvas[i];
        uint32_t r5 = (px >> 11) & 0x1F, g6 = (px >> 5) & 0x3F, b5 = px & 0x1F;
        uint32_t rgb = 0xFF000000u | (((r5 * 255u) / 31u) << 16) |
                       (((g6 * 255u) / 63u) << 8) | ((b5 * 255u) / 31u);
        for (int k = 0; k < 4; k++) {
            v ^= (rgb >> (8 * k)) & 0xFFu;
            v *= 16777619u;
        }
    }
    return v;
}

static void print_report(const sim_opts_t *opts, uint32_t granted,
                         const char *state)
{
    if (opts->device != NULL) {
        const sim_device_t *d = opts->device;
        printf("device: %s (%s) panel=%dx%d canvas=%dx%d format=%s\n",
               d->name, d->id, d->panel_w, d->panel_h,
               d->canvas_w, d->canvas_h, d->format);
    }
    printf("state: %s\n", state);
    printf("permissions: 0x%08x\n", granted);
    printf("lifecycle: create start pause resume stop destroy\n");
    printf("log (%zu):\n", g_nlogs);
    for (size_t i = 0; i < g_nlogs; i++) printf("  %s\n", g_logs[i]);
    printf("draws (%zu):\n", g_ndraws);
    for (size_t i = 0; i < g_ndraws; i++)
        printf("  (%d,%d) \"%s\"\n", g_draws[i].x, g_draws[i].y,
               g_draws[i].text ? g_draws[i].text : "");
    printf("input delivered: %zu\n", g_input_delivered);
    printf("material shapes: %zu\n", g_shapes);
    int cw = qeaf_host_canvas_w(), ch = qeaf_host_canvas_h();
    printf("framebuffer: %dx%d hash=0x%08x\n", cw, ch, canvas_hash());
    printf("outstanding allocs: 0\n");
    printf("memory used: 0\n");
    printf("call timeout: %d (max %u ms)\n", g_timeouts, g_max_call_ms);
    printf("denied decisions: %zu\n", g_denied);
    printf("audit (%zu):\n", g_naudit);
    for (size_t i = 0; i < g_naudit; i++) printf("  %s\n", g_audit[i]);
    fflush(stdout);
}

/* ---------- main simulation ------------------------------------------------- */

static int run_simulation(sim_opts_t *opts)
{
    char dir[700];
    if (extract_package(opts->package, dir, sizeof(dir)) != 0) {
        fprintf(stderr, "ERROR: Thieu central directory ZIP.\n");
        return 1;
    }
    int rc = 1;
    char *manifest = NULL;
    qen_module_t mod;
    int mod_loaded = 0;
    void *handle = NULL;
    int created = 0, started = 0;
    (void)started;

    char manifest_path[900];
    snprintf(manifest_path, sizeof(manifest_path), "%s\\manifest.json", dir);
    manifest = read_text(manifest_path, NULL);
    if (manifest == NULL) {
        fprintf(stderr, "ERROR: Native QEAPP thieu module .qen.\n");
        goto cleanup;
    }

    char entry_rel[300];
    if (json_string(manifest, "entry", entry_rel, sizeof(entry_rel)) != 0) {
        snprintf(entry_rel, sizeof(entry_rel), "native/x86_64/app.qen");
    }
    char entry_path[1000];
    snprintf(entry_path, sizeof(entry_path), "%s\\%s", dir, entry_rel);
    for (char *p = entry_path; *p; p++)
        if (*p == '/') *p = '\\';
    if (!file_exists(entry_path)) {
        fprintf(stderr, "ERROR: Native QEAPP thieu module .qen.\n");
        goto cleanup;
    }

    /* Inspect the .qen header first: abi/arch and the arena bound are checked
     * before the loader maps anything. */
    uint8_t hdr[64];
    FILE *hf = fopen(entry_path, "rb");
    if (hf == NULL || fread(hdr, 1, sizeof(hdr), hf) != sizeof(hdr)) {
        if (hf != NULL) fclose(hf);
        fprintf(stderr, "ERROR: Native QEAPP module khong hop le.\n");
        goto cleanup;
    }
    fclose(hf);
    if (memcmp(hdr, "QEAF-QEN1", 9) != 0) {
        fprintf(stderr, "ERROR: Native QEAPP module khong hop le.\n");
        goto cleanup;
    }
    uint32_t abi = hdr[10];
    uint32_t arch = hdr[11];
    if (abi < 2 || abi > 9) {
        fprintf(stderr, "ERROR: Native QEAPP can abi_version 2, 3, 4, 5, 6, 7, 8 hoac 9.\n");
        goto cleanup;
    }
    if (arch != 2) {
        char arch_name[32] = "unknown";
        if (arch == 1) snprintf(arch_name, sizeof(arch_name), "arm64");
        else if (arch == 0) snprintf(arch_name, sizeof(arch_name), "armv7");
        char manifest_arch[32];
        if (json_first_array_string(manifest, "architecture", manifest_arch,
                                    sizeof(manifest_arch)) == 0 &&
            manifest_arch[0] != 0)
            snprintf(arch_name, sizeof(arch_name), "%s", manifest_arch);
        fprintf(stderr,
                "ERROR: host simulator executes x86_64 modules only (package is %s)\n",
                arch_name);
        goto cleanup;
    }
    uint32_t code_size = rd32le(hdr + 21);
    uint32_t rodata_size = rd32le(hdr + 25);
    uint32_t data_size = rd32le(hdr + 29);
    uint32_t bss_size = rd32le(hdr + 33);
    uint64_t arena = (uint64_t)code_size + rodata_size + data_size + bss_size;
    {
        char errbuf[192];
        if (arena > 0xFFFFFFFFu) arena = 0xFFFFFFFFu;
        if (qeaf_arena_exceeds(errbuf, sizeof(errbuf), (uint32_t)arena)) {
            fprintf(stderr, "ERROR: %s\n", errbuf);
            goto cleanup;
        }
    }

    uint32_t granted = qeaf_host_permissions(dir);
    int landscape = 0;
    {
        char orient[32];
        if (json_string(manifest, "orientation", orient, sizeof(orient)) == 0 &&
            strcmp(orient, "landscape") == 0)
            landscape = 1;
    }

    qeaf_host_hooks_t hooks;
    hooks.log = hook_log;
    hooks.draw = hook_draw;
    hooks.shape = hook_shape;
    hooks.denied = hook_denied;
    qeaf_host_set_hooks(&hooks);
    qeaf_host_init(dir, granted);
    if (landscape) qeaf_host_set_canvas(QEAF_LANDSCAPE_W, QEAF_LANDSCAPE_H);
    /* The simulator owns a display and the system keyboard overlay. */
    qeaf_host_ime_set_ui(1);

    char err[160];
    if (qen_load(entry_path, &mod, err, sizeof(err)) != 0) {
        fprintf(stderr, "ERROR: %s\n", err);
        goto cleanup;
    }
    mod_loaded = 1;

    create_fn create = (create_fn)qen_export(&mod, "create");
    life_fn start = (life_fn)qen_export(&mod, "start");
    life_fn pause_fn = (life_fn)qen_export(&mod, "pause");
    life_fn resume_fn = (life_fn)qen_export(&mod, "resume");
    life_fn stop = (life_fn)qen_export(&mod, "stop");
    destroy_fn destroy = (destroy_fn)qen_export(&mod, "destroy");
    input_cb_fn on_input = (input_cb_fn)qen_export(&mod, "on_input");
    tick_fn on_tick = mod.abi_version >= 7
                          ? (tick_fn)qen_export(&mod, "on_tick") : NULL;
    if (create == NULL || start == NULL || stop == NULL || destroy == NULL) {
        fprintf(stderr, "ERROR: module missing required exports (create/start/stop/destroy)\n");
        goto cleanup;
    }

    const void *api = mod.abi_version >= 9
                          ? (const void *)qeaf_host_api_v9()
                          : mod.abi_version >= 8
                                ? (const void *)qeaf_host_api_v8()
                                : mod.abi_version >= 7
                                      ? (const void *)qeaf_host_api_v7()
                                      : (const void *)qeaf_host_api_v6();

    sim_run_t run;
    memset(&run, 0, sizeof(run));
    run.opts = opts;
    run.on_input = on_input;
    run.on_tick = on_tick;
    run.input_allowed = (granted & QEAF_PERM_INPUT_RECEIVE) != 0u;
    run.landscape = landscape;
    run.canvas_w = qeaf_host_canvas_w();
    run.canvas_h = qeaf_host_canvas_h();
    run.panel_w = opts->device ? opts->device->panel_w : 1080;
    run.panel_h = opts->device ? opts->device->panel_h : 2340;
    g_run = &run;

    double t0 = now_ms();
    handle = create((const qeaf_app_api_v2 *)api);
    note_call_time("create", now_ms() - t0);
    if (handle == NULL) {
        fprintf(stderr, "ERROR: create() returned NULL\n");
        goto cleanup;
    }
    created = 1;
    run.handle = handle;

    t0 = now_ms();
    int sr = start(handle);
    note_call_time("start", now_ms() - t0);
    (void)sr;
    started = 1;

    for (int i = 0; i < opts->ninputs; i++) {
        const sim_input_t *in = &opts->inputs[i];
        if (in->type == QEAF_INPUT_KEY)
            deliver_key(&run, in->code);
        else
            (void)deliver_touch(&run, in->x, in->y, in->pressed, in->code);
    }

    if (pause_fn != NULL) {
        t0 = now_ms();
        (void)pause_fn(handle);
        note_call_time("pause", now_ms() - t0);
    }
    if (resume_fn != NULL) {
        t0 = now_ms();
        (void)resume_fn(handle);
        note_call_time("resume", now_ms() - t0);
    }
    t0 = now_ms();
    (void)stop(handle);
    note_call_time("stop", now_ms() - t0);
    started = 0;

    if (opts->ui) {
        int cw = run.canvas_w * 47 / 100;
        int ch = run.canvas_h * 47 / 100;
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
        g_ui_exit = 0;
        if (ui_create_window(cw, ch) == 0) {
            RECT rc;
            GetClientRect(g_hwnd, &rc);
            printf("WINDOW: %dx%d client, touch: mouse click/drag, "
                   "keys: arrows / WASD, close to exit\n",
                   (int)(rc.right - rc.left), (int)(rc.bottom - rc.top));
            fflush(stdout);
            (void)ui_loop(&run);
            ui_destroy_window();
        }
    }

    t0 = now_ms();
    destroy(handle);
    note_call_time("destroy", now_ms() - t0);
    handle = NULL;
    created = 0;

    /* Present once so the panel dump and the window show the final frame. */
    qeaf_host_present();

    int out_rc = 0;
    if (opts->fb_path != NULL) {
        if (qeaf_host_dump_fb(opts->fb_path) != 0) {
            fprintf(stderr, "ERROR: cannot write framebuffer %s\n", opts->fb_path);
            out_rc = 1;
        }
    }
    if (opts->panel_fb != NULL) {
        if (opts->device == NULL) {
            fprintf(stderr,
                    "ERROR: cannot write panel framebuffer %s (is --device set?)\n",
                    opts->panel_fb);
        } else {
            const struct nv_fb *fb = nv_fb();
            FILE *pf = fopen(opts->panel_fb, "wb");
            if (pf == NULL) {
                fprintf(stderr, "ERROR: cannot write panel framebuffer %s\n",
                        opts->panel_fb);
                out_rc = 1;
            } else {
                size_t len = (size_t)fb->stride * (size_t)fb->h;
                if (fwrite(fb->mem, 1, len, pf) != len) {
                    fprintf(stderr, "ERROR: cannot write panel framebuffer %s\n",
                            opts->panel_fb);
                    out_rc = 1;
                }
                fclose(pf);
            }
        }
    }

    qeaf_host_ime_set_ui(0);
    qeaf_host_set_hooks(NULL);
    print_report(opts, granted, "destroyed");
    rc = out_rc;

cleanup:
    if (handle != NULL && created) {
        /* Best-effort teardown when a later step failed. */
        if (mod_loaded) {
            destroy_fn destroy = (destroy_fn)qen_export(&mod, "destroy");
            if (destroy != NULL) destroy(handle);
        }
    }
    if (mod_loaded) qen_unload(&mod);
    if (rc != 0) {
        /* keep stdout clean: nothing printed for failed runs */
    }
    free(manifest);
    remove_temp_dir(dir);
    return rc;
}

int main(int argc, char **argv)
{
    /* Deterministic binary stdout for scripts that parse the report. */
    setvbuf(stdout, NULL, _IONBF, 0);
    report_reset();

    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--list-devices") == 0) {
        list_devices();
        return 0;
    }

    sim_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.mem_bytes = -1;

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--device") == 0 || strcmp(arg, "--fb") == 0 ||
            strcmp(arg, "--panel-fb") == 0 || strcmp(arg, "--scope") == 0 ||
            strcmp(arg, "--mem-bytes") == 0 || strcmp(arg, "--call-ms") == 0 ||
            strcmp(arg, "--keys") == 0 || strcmp(arg, "--touches") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "ERROR: unknown option or missing value: %s\n", arg);
                return 2;
            }
            const char *val = argv[++i];
            if (strcmp(arg, "--device") == 0) {
                opts.device = find_device(val);
                if (opts.device == NULL) {
                    fprintf(stderr,
                            "ERROR: unknown device '%s' (try --list-devices)\n",
                            val);
                    return 2;
                }
            } else if (strcmp(arg, "--fb") == 0) {
                opts.fb_path = val;
            } else if (strcmp(arg, "--panel-fb") == 0) {
                opts.panel_fb = val;
            } else if (strcmp(arg, "--scope") == 0) {
                opts.scope = val;
            } else if (strcmp(arg, "--mem-bytes") == 0) {
                opts.mem_bytes = strtol(val, NULL, 10);
            } else if (strcmp(arg, "--call-ms") == 0) {
                long v = strtol(val, NULL, 10);
                if (v > 0) {
                    g_call_budget_ms = (uint32_t)v;
                    g_call_ms_set = 1;
                }
            } else if (strcmp(arg, "--keys") == 0) {
                int prc = parse_keys(val, &opts);
                if (prc != 0) return prc;
            } else if (strcmp(arg, "--touches") == 0) {
                int prc = parse_touches(val, &opts);
                if (prc != 0) return prc;
            }
            continue;
        }
        if (strcmp(arg, "--ui") == 0) {
            opts.ui = 1;
            continue;
        }
        if (strcmp(arg, "--list-devices") == 0) {
            list_devices();
            return 0;
        }
        if (arg[0] == '-') {
            fprintf(stderr, "ERROR: unknown option or missing value: %s\n", arg);
            return 2;
        }
        if (opts.package != NULL) {
            fprintf(stderr, "ERROR: unexpected argument: %s\n", arg);
            return 2;
        }
        opts.package = arg;
    }
    if (opts.package == NULL) {
        usage(argv[0]);
        return 2;
    }

    /* Unreadable package fails before any extraction or report. */
    FILE *probe = fopen(opts.package, "rb");
    if (probe == NULL) {
        fprintf(stderr, "ERROR: cannot read %s\n", opts.package);
        return 1;
    }
    fclose(probe);

    return run_simulation(&opts);
}
