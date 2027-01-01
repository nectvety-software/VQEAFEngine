/* Multi-touch demo for qeaf_multitouch.h: tracks every active pointer and
 * reports one-finger pan, two-finger pinch scale and rotation, plus taps. */
#include <stdint.h>
#include <string.h>

#include "qeaf_native_abi.h"
#include "qeaf_multitouch.h"

#define CANVAS_W 720
#define CANVAS_H 1560

static const qeaf_app_api_v6 *g_api;
static qeaf_mt_t g_mt;
static uint32_t g_clock;
static int g_started;

static char *put_str(char *out, const char *s)
{
	while (*s != 0)
		*out++ = *s++;
	return out;
}

static char *put_int(char *out, int32_t value)
{
	char tmp[16];
	int n = 0;
	unsigned int v;
	if (value < 0) {
		*out++ = '-';
		v = (unsigned int)(-value);
	} else {
		v = (unsigned int)value;
	}
	do {
		tmp[n++] = (char)('0' + v % 10u);
		v /= 10u;
	} while (v > 0u);
	while (n > 0)
		*out++ = tmp[--n];
	return out;
}

static void fill_rows(int y0, int y1, uint16_t color)
{
	static uint16_t row[CANVAS_W];
	for (int x = 0; x < CANVAS_W; x++)
		row[x] = color;
	for (int y = y0; y < y1; y++)
		(void)g_api->blit_pixels(0, y, CANVAS_W, 1, CANVAS_W, row);
}

static void text(int x, int y, const char *s, uint32_t size, uint16_t fg)
{
	if (g_api->draw_text_ex != NULL)
		(void)g_api->draw_text_ex(x, y, s, size, 600u, fg, 0x0821);
}

static void draw_pointer(const qeaf_mt_pointer_t *p)
{
	static const uint16_t colors[6] = {0x07FF, 0xF81F, 0xFFE0, 0x07E0, 0xF800, 0xBFFF};
	uint16_t c = colors[p->id % 6u];
	int x0 = p->x - 18, y0 = p->y - 18;
	for (int dy = 0; dy < 36; dy++) {
		if (y0 + dy < 0 || y0 + dy >= CANVAS_H)
			continue;
		for (int dx = 0; dx < 36; dx++) {
			if (x0 + dx < 0 || x0 + dx >= CANVAS_W)
				continue;
			(void)g_api->blit_pixels(x0 + dx, y0 + dy, 1, 1, 1, &c);
		}
	}
}

static void draw(void)
{
	if (!g_started)
		return;
	fill_rows(0, 260, 0x0010);
	fill_rows(260, CANVAS_H, 0x0008);
	text(32, 40, "MULTI-TOUCH", QEAF_TEXT_SIZE_HEADLINE, 0x07FF);
	text(32, 110, "PAN / PINCH / ROTATE / TAP", QEAF_TEXT_SIZE_BODY, 0xBDF7);
	char line[96];
	char *p = put_str(line, "pointers: ");
	p = put_int(p, qeaf_mt_count(&g_mt));
	*p = 0;
	text(32, 210, line, QEAF_TEXT_SIZE_BODY, 0xFFFF);

	p = put_str(line, "pan: ");
	p = put_int(p, qeaf_mt_pan_x(&g_mt) >> 16);
	p = put_str(p, ",");
	p = put_int(p, qeaf_mt_pan_y(&g_mt) >> 16);
	*p = 0;
	text(32, 300, line, QEAF_TEXT_SIZE_BODY, 0xFFFF);

	p = put_str(line, "scale: ");
	p = put_int(p, (int32_t)(((int64_t)qeaf_mt_scale(&g_mt) * 100) / QEAF_MT_ONE));
	p = put_str(p, "%");
	*p = 0;
	text(32, 380, line, QEAF_TEXT_SIZE_BODY, 0xFFFF);

	p = put_str(line, "rotate: ");
	p = put_int(p, qeaf_mt_rotation_mdeg(&g_mt) / 1000);
	p = put_str(p, " deg");
	*p = 0;
	text(32, 460, line, QEAF_TEXT_SIZE_BODY, 0xFFFF);

	for (int i = 0; i < qeaf_mt_count(&g_mt); i++) {
		const qeaf_mt_pointer_t *ptr = qeaf_mt_at(&g_mt, i);
		if (ptr != NULL)
			draw_pointer(ptr);
	}
	text(32, 1460, "DRAG / PINCH / TWIST", QEAF_TEXT_SIZE_LABEL, 0x630C);
}

static void log_event(const qeaf_input_event_t *event)
{
	char line[128];
	char *p = put_str(line, "MT n=");
	p = put_int(p, qeaf_mt_count(&g_mt));
	p = put_str(p, " pan=");
	p = put_int(p, qeaf_mt_pan_x(&g_mt) >> 16);
	p = put_str(p, ",");
	p = put_int(p, qeaf_mt_pan_y(&g_mt) >> 16);
	p = put_str(p, " scale=");
	p = put_int(p, (int32_t)(((int64_t)qeaf_mt_scale(&g_mt) * 100) / QEAF_MT_ONE));
	p = put_str(p, " rot=");
	p = put_int(p, qeaf_mt_rotation_mdeg(&g_mt) / 1000);
	p = put_str(p, " in=");
	p = put_int(p, (int32_t)event->code);
	p = put_str(p, event->pressed ? ":down" : ":up");
	*p = 0;
	g_api->log_utf8(line);
	int32_t tx, ty;
	if (qeaf_mt_take_tap(&g_mt, &tx, &ty)) {
		p = put_str(line, "MT tap ");
		p = put_int(p, tx);
		p = put_str(p, ",");
		p = put_int(p, ty);
		*p = 0;
		g_api->log_utf8(line);
	}
}

void *create(const qeaf_app_api_v6 *base)
{
	if (base == NULL)
		return NULL;
	g_api = base;
	qeaf_mt_init(&g_mt);
	return &g_mt;
}

int start(void *handle)
{
	(void)handle;
	g_started = 1;
	draw();
	return 0;
}

int pause(void *handle) { (void)handle; return 0; }
int resume(void *handle) { (void)handle; return 0; }
int stop(void *handle) { (void)handle; g_started = 0; return 0; }
void destroy(void *handle) { (void)handle; g_started = 0; }

void on_input(void *handle, const qeaf_input_event_t *event)
{
	(void)handle;
	if (!g_started || event == NULL)
		return;
	g_clock += 16u;
	if (qeaf_mt_feed(&g_mt, event, g_clock)) {
		log_event(event);
		draw();
	}
}
