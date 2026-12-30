/* Lifecycle, scaled display and touch/key input for LinuxViolet (QEAF ABI v7).
 * Canvas 1560x720 landscape: 320x240 game x3 in the middle, controls aside. */
#include "qeaf_native_abi.h"
#include "platform_qeaf.h"
#include "game.h"
#include "display.h"
#include "input.h"
#include "config.h"
#include "player.h"
#include "icons.h"

const qeaf_app_api_v7 *g_api;
unsigned long g_now_ms;
DisplayStats displayStats;

enum { CANVAS_W = 1560, CANVAS_H = 720, SCALE = 3, VIEW_X = (CANVAS_W - SCR_W * SCALE) / 2 };
enum { B_A, B_B, B_TRI, B_L1, B_START, B_SELECT, B_CROSS, B_CIRCLE, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_COUNT };
enum { STICK_X = 150, STICK_Y = 480, STICK_R = 100 };

static const uint16_t *s_frame;
static uint16_t s_row[SCR_W * SCALE * SCALE];
static unsigned s_held, s_latched, s_touch_bit;
static float s_stick_x, s_stick_y;
static int s_stick_on, s_sprint, s_dirty_panels = 1, s_ready;
static unsigned long s_last_frame;

/* icon[0] on foot, icon[1] while driving */
struct Button { short x, y, w, h; unsigned char bit; unsigned char icon[2]; };
static const Button kButtons[] = {
  {   30,  90, 115,  80, B_START,  { IC_PAUSE,  IC_PAUSE } },
  {  155,  90, 115,  80, B_SELECT, { IC_MAP,    IC_MAP } },
  { 1330,  90, 150,  80, B_CIRCLE, { IC_BACK,   IC_BACK } },
  { 1280, 250, 115, 115, B_TRI,    { IC_CAR,    IC_EXIT } },
  { 1415, 250, 115, 115, B_L1,     { IC_TARGET, IC_PARKING } },
  { 1280, 420, 115, 150, B_B,      { IC_SHOOT,  IC_BRAKE } },
  { 1415, 420, 115, 150, B_A,      { IC_RUN,    IC_GAS } },
};
static int s_driving;

/* White glyph blended over the button colour (RGB565). */
static void draw_icon(int x, int y, int icon, uint16_t bg) {
  static uint16_t px[ICON_SIZE * ICON_SIZE];
  const int br = bg >> 11, bgn = (bg >> 5) & 63, bb = bg & 31;
  for (int i = 0; i < ICON_SIZE * ICON_SIZE; i++) {
    const int a = kIcons[icon][i];
    const int r = br + (31 - br) * a / 255, g = bgn + (63 - bgn) * a / 255, b = bb + (31 - bb) * a / 255;
    px[i] = (uint16_t)(r << 11 | g << 5 | b);
  }
  g_api->blit_pixels(x, y, ICON_SIZE, ICON_SIZE, ICON_SIZE, px);
}

bool display_init() { return true; }
void display_present(const uint16_t *fb) { s_frame = fb; displayStats.offered++; displayStats.shown++; }
void input_init() {}

InputState input_read() {
  const unsigned b = s_held | s_latched;   /* a tap shorter than a frame still counts */
  s_latched = 0;
  InputState in = {};
  in.stickX = s_stick_x;
  in.stickY = s_stick_y;
  if (b & (1u << B_LEFT))  in.stickX = -1;
  if (b & (1u << B_RIGHT)) in.stickX = 1;
  if (b & (1u << B_UP))    in.stickY = -1;
  if (b & (1u << B_DOWN))  in.stickY = 1;
  /* One finger only: dragging the stick far up also holds A (sprint / gas). */
  in.a = (b & (1u << B_A)) || s_sprint;
  in.b = b & (1u << B_B);
  in.triangle = b & (1u << B_TRI);
  in.l1 = b & (1u << B_L1);
  in.start = b & (1u << B_START);
  in.select = b & (1u << B_SELECT);
  in.cross = b & (1u << B_CROSS);
  in.circle = b & (1u << B_CIRCLE);
  in.any = b || in.stickX != 0 || in.stickY != 0;
  return in;
}

static void draw_panels() {
  g_api->fill_rounded_rect(0, 0, VIEW_X, CANVAS_H, 0, 0x0000);
  g_api->fill_rounded_rect(CANVAS_W - VIEW_X, 0, VIEW_X, CANVAS_H, 0, 0x0000);
  g_api->fill_rounded_rect(STICK_X - STICK_R, STICK_Y - STICK_R, 2 * STICK_R, 2 * STICK_R, STICK_R, 0x2124);
  g_api->fill_rounded_rect(STICK_X + (int)(s_stick_x * 60) - 40, STICK_Y + (int)(s_stick_y * 60) - 40,
                           80, 80, 40, s_sprint ? 0xFD20 : 0x7BEF);
  for (const Button &k : kButtons) {
    const uint16_t bg = (s_held & (1u << k.bit)) ? 0xFD20 : 0x39E7;
    g_api->fill_rounded_rect(k.x, k.y, k.w, k.h, 24, bg);
    draw_icon(k.x + (k.w - ICON_SIZE) / 2, k.y + (k.h - ICON_SIZE) / 2, k.icon[s_driving], bg);
  }
  s_dirty_panels = 0;
}

static void present() {
  const int driving = player.mode == PM_CAR;
  if (driving != s_driving) { s_driving = driving; s_dirty_panels = 1; }
  if (s_dirty_panels) draw_panels();
  if (!s_frame) return;
  for (int y = 0; y < SCR_H; y++) {
    const uint16_t *src = s_frame + y * SCR_W;
    uint16_t *dst = s_row;
    for (int x = 0; x < SCR_W; x++) { const uint16_t c = src[x]; *dst++ = c; *dst++ = c; *dst++ = c; }
    for (int i = 0; i < SCR_W * SCALE; i++) s_row[SCR_W * SCALE + i] = s_row[2 * SCR_W * SCALE + i] = s_row[i];
    g_api->blit_pixels(VIEW_X, y * SCALE, SCR_W * SCALE, SCALE, SCR_W * SCALE, s_row);
  }
}

static float unit(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }

static void stick_move(int x, int y) {
  const float fx = (float)(x - STICK_X) / STICK_R, fy = (float)(y - STICK_Y) / STICK_R;
  s_stick_x = unit(fx);
  s_stick_y = unit(fy);
  if (s_stick_x > -0.15f && s_stick_x < 0.15f) s_stick_x = 0;
  if (s_stick_y > -0.15f && s_stick_y < 0.15f) s_stick_y = 0;
  s_sprint = fy < -1.4f;
}

static void touch(int x, int y, int down) {
  s_dirty_panels = 1;
  if (!down) {
    s_held &= ~s_touch_bit;
    s_touch_bit = 0;
    s_stick_on = s_sprint = 0;
    s_stick_x = s_stick_y = 0;
    return;
  }
  if (s_stick_on) { stick_move(x, y); return; }
  if (s_touch_bit) return;
  if (x < VIEW_X && y > 220) { s_stick_on = 1; stick_move(x, y); return; }
  for (const Button &k : kButtons)
    if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) {
      s_touch_bit = 1u << k.bit;
      s_held |= s_touch_bit;
      s_latched |= s_touch_bit;
    }
}

/* Linux evdev key codes (USB / Bluetooth keyboard, Back gesture). */
static int key_bit(unsigned code) {
  switch (code) {
    case 103: case 17: return B_UP;      case 108: case 31: return B_DOWN;
    case 105: case 30: return B_LEFT;    case 106: case 32: return B_RIGHT;
    case 57: case 42: return B_A;        case 45: return B_B;
    case 18: return B_TRI;               case 16: return B_L1;
    case 28: return B_START;             case 15: return B_SELECT;
    case 46: return B_CROSS;             case 1: case 14: case 158: return B_CIRCLE;
    default: return -1;
  }
}

extern "C" {
__attribute__((visibility("default"))) void *create(const qeaf_app_api_v6 *);
__attribute__((visibility("default"))) int start(void *);
__attribute__((visibility("default"))) int pause(void *);
__attribute__((visibility("default"))) int resume(void *);
__attribute__((visibility("default"))) int stop(void *);
__attribute__((visibility("default"))) void destroy(void *);
__attribute__((visibility("default"))) void on_input(void *, const qeaf_input_event_t *);
__attribute__((visibility("default"))) int on_tick(void *, uint64_t, uint32_t);

void *create(const qeaf_app_api_v6 *api) {
  g_api = qeaf_api_v7(api);
  return g_api ? &s_ready : NULL;
}

int start(void *) {
  g_now_ms = (unsigned long)g_api->now_ms();
  if (!s_ready) {
    game_setup();
    if (!platform_ok()) return -1;
    s_ready = 1;
  }
  g_now_ms += 33;
  game_loop();
  s_last_frame = g_now_ms;
  s_dirty_panels = 1;
  present();
  return 0;
}

int pause(void *) { s_held = s_latched = s_touch_bit = 0; s_stick_on = s_sprint = 0; s_stick_x = s_stick_y = 0; return 0; }
int resume(void *) { s_dirty_panels = 1; return 0; }
int stop(void *h) { return pause(h); }
void destroy(void *) {}

void on_input(void *, const qeaf_input_event_t *e) {
  if (e->type == QEAF_INPUT_TOUCH) { touch(e->x, e->y, e->pressed); return; }
  const int bit = key_bit(e->code);
  if (bit < 0) return;
  if (e->pressed) { s_held |= 1u << bit; s_latched |= 1u << bit; }
  else s_held &= ~(1u << bit);
}

int on_tick(void *, uint64_t now, uint32_t) {
  g_now_ms = (unsigned long)now;
  if (s_ready && g_now_ms - s_last_frame >= 33) {   /* about 30 fps */
    s_last_frame = g_now_ms;
    game_loop();
    present();
  }
  return 0;
}

}
