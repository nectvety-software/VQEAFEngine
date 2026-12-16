/* doomgeneric platform layer for QEAF ABI v7.
 *
 * Doom runs at its native 320x200 palette resolution. Every frame is expanded
 * to RGB565 and blitted into the landscape canvas (1560x720) at 3x, centred.
 * The joystick and A/B/X/Y pad come from qeaf_gamepad_ui.h, shared by games
 * and this port. ABI v7 has no audio, so the game is silent.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "qeaf_native_abi.h"
#include "qeaf_gamepad_ui.h"
#include "doom/doomgeneric.h"
#include "doom/doomkeys.h"
#define CMAP256 1
#include "doom/i_video.h"

#define DOOM_WAD_PATH "assets/doom1.wad"
#define DOOM_WAD_ALT  "apps/org.vqeaf.doom/assets/doom1.wad"

#define CANVAS_W 1560
#define CANVAS_H 720
#define SCALE 3
#define DEST_W (DOOMGENERIC_RESX * SCALE)
#define DEST_H (DOOMGENERIC_RESY * SCALE)

typedef struct {
	const qeaf_app_api_v7 *api;
	int started;
	int dead;
	int wad_ok;
	uint64_t start_ms;
	unsigned char *wad;
	size_t wad_size;
	qeaf_gamepad_t pad;
	int32_t pad_dirs;
	uint32_t pad_buttons;
} doom_state;

static doom_state g;

const unsigned char *nova_wad_data;
size_t nova_wad_size;

/* DG_GetKey queue. */
static struct {
	unsigned char key;
	unsigned char pressed;
} keyq[64];
static int qhead, qtail;

static void key_push(unsigned char key, int pressed)
{
	int next = (qtail + 1) % 64;
	if (next == qhead)
		return;
	keyq[qtail].key = key;
	keyq[qtail].pressed = (unsigned char)(pressed ? 1 : 0);
	qtail = next;
}

static int key_pop(int *pressed, unsigned char *key)
{
	if (qhead == qtail)
		return 0;
	*key = keyq[qhead].key;
	*pressed = keyq[qhead].pressed;
	qhead = (qhead + 1) % 64;
	return 1;
}

/* ---------------- doomgeneric platform API ---------------- */

void DG_Init(void)
{
	g.api->read_file(DOOM_WAD_PATH, (void **)&g.wad, &g.wad_size);
	if (g.wad == NULL)
		g.api->read_file(DOOM_WAD_ALT, (void **)&g.wad, &g.wad_size);
	if (g.wad != NULL && g.wad_size > 0) {
		g.wad_ok = 1;
		nova_wad_data = g.wad;
		nova_wad_size = g.wad_size;
		if (g.api->log_utf8 != NULL) {
			char msg[64];
			snprintf(msg, sizeof(msg), "doom: wad=%u",
				 (unsigned)g.wad_size);
			g.api->log_utf8(msg);
		}
	} else if (g.api->log_utf8 != NULL) {
		g.api->log_utf8("doom: WAD READ FAILED");
	}
}

void DG_SetWindowTitle(const char *title) { (void)title; }

void DG_DrawFrame(void)
{
	static uint16_t row[DEST_W];
	if (g.api == NULL || g.api->blit_pixels == NULL || g.dead)
		return;

	const uint8_t *src = (const uint8_t *)DG_ScreenBuffer;
	int x0 = (CANVAS_W - DEST_W) / 2;
	int y0 = (CANVAS_H - DEST_H) / 2;

	for (int dy = 0; dy < DEST_H; dy++) {
		int sy = dy / SCALE;
		const uint8_t *line = src + (size_t)sy * DOOMGENERIC_RESX;
		for (int dx = 0; dx < DEST_W; dx++) {
			struct color c = colors[line[dx / SCALE]];
			row[dx] = (uint16_t)(((c.r & 0xF8) << 8) |
					     ((c.g & 0xFC) << 3) |
					     (c.b >> 3));
		}
		(void)g.api->blit_pixels(x0, y0 + dy, DEST_W, 1, DEST_W, row);
	}
	qeaf_gamepad_draw((const qeaf_app_api_v6 *)g.api, &g.pad);
}

void DG_SleepMs(uint32_t ms) { (void)ms; }

uint32_t DG_GetTicksMs(void)
{
	if (g.api == NULL || g.api->now_ms == NULL)
		return 0;
	uint64_t now = g.api->now_ms();
	if (g.start_ms == 0)
		g.start_ms = now;
	return (uint32_t)(now - g.start_ms);
}

int DG_GetKey(int *pressed, unsigned char *key)
{
	if (pressed == NULL || key == NULL)
		return 0;
	return key_pop(pressed, key);
}

/* ---------------- input ---------------- */

static int map_key(uint32_t code)
{
	switch (code) {
	case 103: return KEY_UPARROW;
	case 108: return KEY_DOWNARROW;
	case 105: return KEY_LEFTARROW;
	case 106: return KEY_RIGHTARROW;
	case 28:  return KEY_ENTER;
	case 1:   return KEY_ESCAPE;
	case 57:  return ' ';
	case 15:  return KEY_TAB;
	case 14:  return KEY_BACKSPACE;
	case 29:  return KEY_RCTRL;
	case 42:
	case 54:  return KEY_RSHIFT;
	case 56:  return KEY_RALT;
	case 2: return '1'; case 3: return '2'; case 4: return '3';
	case 5: return '4'; case 6: return '5'; case 7: return '6';
	case 8: return '7'; case 9: return '8'; case 10: return '9';
	case 11: return '0'; case 12: return '-'; case 13: return '=';
	case 16: return 'Q'; case 17: return 'W'; case 18: return 'E';
	case 19: return 'R'; case 20: return 'T'; case 21: return 'Y';
	case 22: return 'U'; case 23: return 'I'; case 24: return 'O';
	case 25: return 'P'; case 26: return '['; case 27: return ']';
	case 30: return 'A'; case 31: return 'S'; case 32: return 'D';
	case 33: return 'F'; case 34: return 'G'; case 35: return 'H';
	case 36: return 'J'; case 37: return 'K'; case 38: return 'L';
	case 39: return ';'; case 40: return '\'';
	case 44: return 'Z'; case 45: return 'X'; case 46: return 'C';
	case 47: return 'V'; case 48: return 'B'; case 49: return 'N';
	case 50: return 'M';
	case 59: return KEY_F1; case 60: return KEY_F2; case 61: return KEY_F3;
	case 62: return KEY_F4; case 63: return KEY_F5; case 64: return KEY_F6;
	case 65: return KEY_F7; case 66: return KEY_F8; case 67: return KEY_F9;
	case 68: return KEY_F10; case 87: return KEY_F11; case 88: return KEY_F12;
	default: return 0;
	}
}

static int dir_key(int bit)
{
	switch (bit) {
	case 1: return KEY_UPARROW;
	case 2: return KEY_DOWNARROW;
	case 4: return KEY_LEFTARROW;
	case 8: return KEY_RIGHTARROW;
	default: return 0;
	}
}

static void pad_button_emit(int button, int down)
{
	switch (button) {
	case QEAF_GP_A:
		key_push(KEY_RCTRL, down);
		break;
	case QEAF_GP_B:
		/* Use, menu forward and menu confirm in one face button. */
		key_push(' ', down);
		key_push('y', down);
		key_push('Y', down);
		key_push(KEY_ENTER, down);
		break;
	case QEAF_GP_X:
		key_push(KEY_RSHIFT, down);
		break;
	case QEAF_GP_Y:
		key_push(KEY_ENTER, down);
		break;
	default:
		break;
	}
}

static void pad_to_doom(void)
{
	int32_t ax = qeaf_gamepad_axis_x(&g.pad);
	int32_t ay = qeaf_gamepad_axis_y(&g.pad);
	int32_t dirs = 0;
	if (ax < -250) dirs |= 4;
	if (ax > 250) dirs |= 8;
	if (ay < -250) dirs |= 1;
	if (ay > 250) dirs |= 2;
	int32_t changed = dirs ^ g.pad_dirs;
	for (int bit = 1; bit <= 8; bit <<= 1)
		if (changed & bit)
			key_push((unsigned char)dir_key(bit), (dirs & bit) != 0);
	g.pad_dirs = dirs;

	uint32_t held = 0;
	for (int i = 0; i < QEAF_GP_BUTTONS; i++)
		if (qeaf_gamepad_held(&g.pad, i))
			held |= 1u << (unsigned)i;
	uint32_t changedb = held ^ g.pad_buttons;
	for (int i = 0; i < QEAF_GP_BUTTONS; i++)
		if (changedb & (1u << (unsigned)i))
			pad_button_emit(i, (held & (1u << (unsigned)i)) != 0);
	g.pad_buttons = held;
}

/* ---------------- QEAF lifecycle ---------------- */

void *create(const qeaf_app_api_v6 *base)
{
	const qeaf_app_api_v7 *api = qeaf_api_v7(base);
	if (api == NULL)
		return NULL;
	memset(&g, 0, sizeof(g));
	g.api = api;
	g.start_ms = 0;
	qeaf_gamepad_init(&g.pad);
	return &g;
}

int start(void *handle)
{
	(void)handle;
	static char arg0[] = "doom";
	static char arg1[] = "-iwad";
	static char arg2[] = "doom1.wad";
	static char arg3[] = "-mb";
	static char arg4[] = "4";
	char *argv[] = { arg0, arg1, arg2, arg3, arg4, NULL };
	qeaf_gamepad_layout_landscape(&g.pad, CANVAS_W, CANVAS_H);
	g.start_ms = g.api->now_ms();
	g.started = 1;
	if (g.api->log_utf8 != NULL)
		g.api->log_utf8("doom: create begin");
	doomgeneric_Create(5, argv);
	if (g.api->log_utf8 != NULL)
		g.api->log_utf8("doom: create returned");
	return 0;
}

int pause(void *handle) { (void)handle; return 0; }
int resume(void *handle) { (void)handle; return 0; }
int stop(void *handle) { (void)handle; g.dead = 1; return 0; }

void destroy(void *handle)
{
	(void)handle;
	if (g.wad != NULL && g.api != NULL && g.api->free != NULL)
		g.api->free(g.wad);
	g.wad = NULL;
	g.wad_size = 0;
	nova_wad_data = NULL;
	nova_wad_size = 0;
}

void on_input(void *handle, const qeaf_input_event_t *ev)
{
	(void)handle;
	if (ev == NULL || g.dead)
		return;
	if (ev->type == QEAF_INPUT_KEY) {
		int k = map_key(ev->code);
		if (k != 0)
			key_push((unsigned char)k, ev->pressed != 0);
		return;
	}
	if (ev->type == QEAF_INPUT_TOUCH)
		qeaf_gamepad_feed(&g.pad, ev);
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
	(void)handle; (void)now_ms;
	if (g.dead)
		return 1;
	qeaf_gamepad_tick(&g.pad, dt_ms);
	pad_to_doom();
	doomgeneric_Tick();
	return 0;
}

void nova_doom_abort(int status)
{
	(void)status;
	g.dead = 1;
}
