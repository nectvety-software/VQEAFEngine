/* Gamepad UI demo: the reusable qeaf_gamepad_ui.h in a landscape QEAPP.
 * Drag the left stick and press A/B/X/Y; the buttons are multi-touch and
 * animate while held. No assets, no audio. */
#include <stdint.h>
#include <string.h>

#include "qeaf_native_abi.h"
#include "qeaf_gamepad_ui.h"

#define CANVAS_W 1560
#define CANVAS_H 720

static const qeaf_app_api_v7 *g_api;
static qeaf_gamepad_t g_pad;
static int g_started;

static void fill_bg(void)
{
	static uint16_t row[CANVAS_W];
	for (int y = 0; y < CANVAS_H; y++) {
		uint16_t c = y < 260 ? 0x0010 : y < 560 ? 0x0008 : 0x0000;
		for (int x = 0; x < CANVAS_W; x++)
			row[x] = c;
		(void)g_api->blit_pixels(0, y, CANVAS_W, 1, CANVAS_W, row);
	}
}

static void text(int x, int y, const char *s, uint32_t size, uint16_t fg)
{
	if (g_api->draw_text_ex != NULL)
		(void)g_api->draw_text_ex(x, y, s, size, 600u, fg, 0x0821);
}

static void draw_static(void)
{
	fill_bg();
	text(80, 40, "GEAR PAD", QEAF_TEXT_SIZE_DISPLAY, 0x07FF);
	text(80, 112, "MULTI-TOUCH JOYSTICK + A B X Y", QEAF_TEXT_SIZE_BODY,
	     0xBDF7);
	text(80, 628, "DRAG THE STICK  /  TAP A B X Y", QEAF_TEXT_SIZE_LABEL,
	     0x630C);
}

static void draw(void)
{
	if (!g_started)
		return;
	qeaf_gamepad_draw((const qeaf_app_api_v6 *)g_api, &g_pad);
}

void *create(const qeaf_app_api_v6 *base)
{
	const qeaf_app_api_v7 *api = qeaf_api_v7(base);
	if (api == NULL)
		return NULL;
	g_api = api;
	qeaf_gamepad_init(&g_pad);
	return &g_pad;
}

int start(void *handle)
{
	(void)handle;
	qeaf_gamepad_layout_landscape(&g_pad, CANVAS_W, CANVAS_H);
	g_started = 1;
	draw_static();
	draw();
	return 0;
}

int pause(void *handle) { (void)handle; return 0; }
int resume(void *handle) { (void)handle; return 0; }
void stop(void *handle) { (void)handle; g_started = 0; }
void destroy(void *handle) { (void)handle; g_started = 0; }

void on_input(void *handle, const qeaf_input_event_t *event)
{
	(void)handle;
	qeaf_gamepad_feed(&g_pad, event);
	qeaf_gamepad_clear_edges(&g_pad);
	draw();
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
	(void)handle; (void)now_ms;
	qeaf_gamepad_tick(&g_pad, dt_ms);
	draw();
	return 0;
}
