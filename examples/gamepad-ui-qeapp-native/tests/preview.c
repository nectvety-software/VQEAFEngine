/* Host preview/test for qeaf_gamepad_ui.h: fake v6 API paints into a
 * 1560x720 RGB565 canvas and writes a PPM for visual review. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_gamepad_ui.h"

#define W 1560
#define H 720
static uint16_t fb[H][W];

static int clip_fill(int x, int y, int w, int h, int radius, uint16_t color)
{
	if (w <= 0 || h <= 0)
		return 0;
	for (int py = y; py < y + h; py++) {
		int left = 0, right = 0;
		if (qeaf_rounded_rect_row(x, y, w, h, radius, py, &left, &right) != 0)
			continue;
		int x0 = left, x1 = right;
		if (x0 < 0) x0 = 0;
		if (x1 > W) x1 = W;
		if (py < 0 || py >= H)
			continue;
		for (int px = x0; px < x1; px++)
			fb[py][px] = color;
	}
	return 0;
}

static int fake_fill(int x, int y, int w, int h, int radius, uint16_t color)
{
	return clip_fill(x, y, w, h, radius, color);
}
static int fake_elev(int x, int y, int w, int h, int radius, uint32_t level)
{ (void)x;(void)y;(void)w;(void)h;(void)radius;(void)level; return 0; }
static int fake_text(int x, int y, const char *s, uint32_t size, uint32_t weight,
		     uint16_t fg, uint16_t bg)
{ (void)x;(void)y;(void)s;(void)size;(void)weight;(void)fg;(void)bg; return 0; }
static int fake_measure(const char *s, uint32_t size, qeaf_text_metrics_t *m)
{ (void)s; m->width = 0; m->height = (int32_t)(size / 8) * 8; m->advance = 8; return 0; }

static void putppm(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) return;
	fprintf(f, "P6\n%d %d\n255\n", W, H);
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			uint16_t v = fb[y][x];
			unsigned char p[3] = {
				(unsigned char)(((v >> 11) & 31) * 255 / 31),
				(unsigned char)(((v >> 5) & 63) * 255 / 63),
				(unsigned char)((v & 31) * 255 / 31) };
			fwrite(p, 1, 3, f);
		}
	fclose(f);
}

int main(int argc, char **argv)
{
	qeaf_app_api_v6 api;
	memset(&api, 0, sizeof(api));
	api.size = sizeof(api);
	api.abi_version = 6;
	api.fill_rounded_rect = fake_fill;
	api.draw_elevation = fake_elev;
	api.draw_text_ex = fake_text;
	api.measure_text = fake_measure;

	for (int y = 0; y < H; y++) {
		uint16_t c = y < 260 ? 0x0010 : y < 560 ? 0x0008 : 0x0000;
		for (int x = 0; x < W; x++) fb[y][x] = c;
	}

	qeaf_gamepad_t gp;
	qeaf_gamepad_init(&gp);
	qeaf_gamepad_layout_landscape(&gp, W, H);

	/* One finger drags the stick, two more hold A and X. */
	qeaf_input_event_t ev;
	memset(&ev, 0, sizeof(ev));
	ev.type = QEAF_INPUT_TOUCH;
	ev.code = 1; ev.x = 150; ev.y = 410; ev.pressed = 1;
	qeaf_gamepad_feed(&gp, &ev);
	ev.code = 1; ev.x = 105; ev.y = 395; ev.pressed = 1;
	qeaf_gamepad_feed(&gp, &ev);
	ev.code = 2; ev.x = gp.btn[QEAF_GP_A].cx;
	ev.y = gp.btn[QEAF_GP_A].cy; ev.pressed = 1;
	qeaf_gamepad_feed(&gp, &ev);
	ev.code = 3; ev.x = gp.btn[QEAF_GP_X].cx;
	ev.y = gp.btn[QEAF_GP_X].cy; ev.pressed = 1;
	qeaf_gamepad_feed(&gp, &ev);
	qeaf_gamepad_tick(&gp, 140);

	qeaf_gamepad_draw(&api, &gp);
	putppm(argc > 1 ? argv[1] : "/tmp/gamepad-ui.ppm");

	printf("axis=%d,%d A=%d X=%d pressedA=%d\n",
	       qeaf_gamepad_axis_x(&gp), qeaf_gamepad_axis_y(&gp),
	       qeaf_gamepad_held(&gp, QEAF_GP_A),
	       qeaf_gamepad_held(&gp, QEAF_GP_X),
	       qeaf_gamepad_pressed(&gp, QEAF_GP_A));
	return (qeaf_gamepad_held(&gp, QEAF_GP_A) &&
		qeaf_gamepad_held(&gp, QEAF_GP_X) &&
		qeaf_gamepad_axis_x(&gp) < 0) ? 0 : 1;
}
