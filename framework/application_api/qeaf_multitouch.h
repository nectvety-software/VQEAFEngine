/* QEAF multi-touch gesture tracker (header-only, freestanding, no libc).
 *
 * The host delivers touch events through on_input() as qeaf_input_event_t:
 * TOUCH events carry the pointer id in `code` and canvas coordinates in x/y.
 * Feed every event to qeaf_mt_feed() and read the combined gesture state:
 *
 *   qeaf_mt_t mt;
 *   qeaf_mt_init(&mt);
 *   void on_input(void *h, const qeaf_input_event_t *e) {
 *       if (qeaf_mt_feed(&mt, e, now_ms)) draw();
 *   }
 *   // one-finger drag:   qeaf_mt_pan_x/y(&mt)
 *   // pinch zoom:        qeaf_mt_scale(&mt)          (Q16.16, 65536 = 1.0)
 *   // two-finger rotate: qeaf_mt_rotation_mdeg(&mt)  (millidegrees)
 *   // taps:              qeaf_mt_take_tap(&mt, &x, &y)
 *
 * All positions and deltas are in canvas pixels; pan/centroid use Q16.16.
 * The tracker is pure state: no allocation, no syscalls, works on ABI v6+.
 */
#ifndef QEAF_MULTITOUCH_H
#define QEAF_MULTITOUCH_H

#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"

#define QEAF_MT_MAX_POINTERS 10

/* Q16.16 scale unit: 1.0 == no zoom. */
#define QEAF_MT_ONE (1 << 16)

/* Tap recognition limits. */
#define QEAF_MT_TAP_SLOP 24
#define QEAF_MT_TAP_MS 400

typedef struct {
	uint32_t id;
	int32_t x, y;
	int32_t start_x, start_y;
	uint32_t down_ms;
	int32_t active;
} qeaf_mt_pointer_t;

typedef struct {
	qeaf_mt_pointer_t ptr[QEAF_MT_MAX_POINTERS];
	int32_t count;
	int32_t max_count;
	int32_t last_cx, last_cy;      /* Q16.16 centroid of the previous event */
	int32_t pan_x, pan_y;          /* Q16.16 accumulation since reset */
	int32_t last_dist;             /* Q16.16 average distance from centroid */
	int32_t last_angle;            /* millidegrees, wrapped */
	int32_t scale;                 /* Q16.16, 65536 = 1.0 */
	int32_t rotation_mdeg;         /* accumulated since reset */
	int32_t have_geometry;         /* last_* values are valid */
	int32_t tap_x, tap_y;
	int32_t tap_count;             /* taps not yet consumed */
	uint32_t last_event_ms;
	int32_t was_multi;             /* gesture currently has >= 2 fingers */
} qeaf_mt_t;

static inline int32_t qeaf_mt_abs32(int32_t v) { return v < 0 ? -v : v; }

static inline uint32_t qeaf_mt_isqrt64(uint64_t v)
{
	uint64_t bit = (uint64_t)1 << 62;
	uint64_t res = 0;
	while (bit > v)
		bit >>= 2;
	while (bit != 0) {
		if (v >= res + bit) {
			v -= res + bit;
			res = (res >> 1) + bit;
		} else {
			res >>= 1;
		}
		bit >>= 2;
	}
	return (uint32_t)res;
}

/* atan2 in millidegrees, integer-only. Result is wrapped to (-180000, 180000]. */
static inline int32_t qeaf_mt_atan2_mdeg(int32_t y, int32_t x)
{
	if (x == 0 && y == 0)
		return 0;
	int64_t ay = y < 0 ? -(int64_t)y : (int64_t)y;
	int64_t ax = x < 0 ? -(int64_t)x : (int64_t)x;
	int neg_x = x < 0;
	int flip = 0;
	if (ay > ax) {
		int64_t t = ax;
		ax = ay;
		ay = t;
		flip = 1;
	}
	/* Ratio ay/ax in 0..1 as Q16.16. Rational atan approximation:
	 * atan(r) ~= r * (45 - r * (16 - r * 5)) degrees, error < 0.2 deg. */
	int32_t r = (int32_t)((ay << 16) / ax);
	int32_t r2 = (int32_t)(((int64_t)r * r) >> 16);
	int32_t r3 = (int32_t)(((int64_t)r2 * r) >> 16);
	int32_t deg_q16 = r * 45 - r2 * 16 + r3 * 5;
	int32_t mdeg = (int32_t)(((int64_t)deg_q16 * 1000) >> 16);
	if (flip)
		mdeg = 90000 - mdeg;
	if (neg_x)
		mdeg = 180000 - mdeg;
	if (mdeg > 180000)
		mdeg -= 360000;
	return mdeg;
}

static inline int32_t qeaf_mt_wrap_mdeg(int32_t d)
{
	while (d > 180000)
		d -= 360000;
	while (d <= -180000)
		d += 360000;
	return d;
}

/* Volatile byte copies keep the compiler from synthesizing memcpy/memset. */
static inline void qeaf_mt_zero(void *dst, size_t size)
{
	volatile uint8_t *d = (volatile uint8_t *)dst;
	for (size_t i = 0; i < size; i++)
		d[i] = 0;
}

static inline void qeaf_mt_copy_ptr(qeaf_mt_pointer_t *dst,
				    const qeaf_mt_pointer_t *src)
{
	volatile uint8_t *d = (volatile uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;
	for (size_t i = 0; i < sizeof(*src); i++)
		d[i] = s[i];
}

static inline void qeaf_mt_init(qeaf_mt_t *mt)
{
	if (mt == NULL)
		return;
	qeaf_mt_zero(mt, sizeof(*mt));
	mt->scale = QEAF_MT_ONE;
}

static inline int qeaf_mt_count(const qeaf_mt_t *mt)
{
	return mt == NULL ? 0 : mt->count;
}

static inline int qeaf_mt_is_multi(const qeaf_mt_t *mt)
{
	return mt != NULL && mt->count >= 2;
}

static inline const qeaf_mt_pointer_t *qeaf_mt_at(const qeaf_mt_t *mt, int index)
{
	if (mt == NULL || index < 0 || index >= mt->count)
		return NULL;
	return &mt->ptr[index];
}

static inline int qeaf_mt_find(const qeaf_mt_t *mt, uint32_t id)
{
	if (mt == NULL)
		return -1;
	for (int i = 0; i < mt->count; i++)
		if (mt->ptr[i].id == id && mt->ptr[i].active)
			return i;
	return -1;
}

static inline void qeaf_mt_geometry(const qeaf_mt_t *mt, int32_t *cx, int32_t *cy,
				    int32_t *dist, int32_t *angle)
{
	if (mt == NULL || mt->count <= 0) {
		*cx = *cy = *dist = *angle = 0;
		return;
	}
	int64_t sx = 0, sy = 0;
	for (int i = 0; i < mt->count; i++) {
		sx += mt->ptr[i].x;
		sy += mt->ptr[i].y;
	}
	int32_t qx = (int32_t)((sx << 16) / mt->count);
	int32_t qy = (int32_t)((sy << 16) / mt->count);
	*cx = qx;
	*cy = qy;
	if (mt->count < 2) {
		*dist = 0;
		*angle = 0;
		return;
	}
	uint64_t total_d = 0;
	for (int i = 0; i < mt->count; i++) {
		int64_t dx = ((int64_t)mt->ptr[i].x << 16) - qx;
		int64_t dy = ((int64_t)mt->ptr[i].y << 16) - qy;
		uint64_t mag2 = (uint64_t)(dx * dx) + (uint64_t)(dy * dy);
		total_d += qeaf_mt_isqrt64(mag2);
	}
	*dist = (int32_t)(total_d / (uint64_t)mt->count);
	/* Rotation is the angle of the vector between the first two pointers;
	 * it is stable for the common two-finger twist and for extra fingers
	 * resting on the canvas. */
	*angle = qeaf_mt_atan2_mdeg(mt->ptr[1].y - mt->ptr[0].y,
				    mt->ptr[1].x - mt->ptr[0].x);
}

static inline int32_t qeaf_mt_centroid_x(const qeaf_mt_t *mt)
{
	int32_t cx, cy, d, a;
	qeaf_mt_geometry(mt, &cx, &cy, &d, &a);
	return cx;
}

static inline int32_t qeaf_mt_centroid_y(const qeaf_mt_t *mt)
{
	int32_t cx, cy, d, a;
	qeaf_mt_geometry(mt, &cx, &cy, &d, &a);
	return cy;
}

static inline int32_t qeaf_mt_pan_x(const qeaf_mt_t *mt)
{
	return mt == NULL ? 0 : mt->pan_x;
}

static inline int32_t qeaf_mt_pan_y(const qeaf_mt_t *mt)
{
	return mt == NULL ? 0 : mt->pan_y;
}

static inline int32_t qeaf_mt_scale(const qeaf_mt_t *mt)
{
	return mt == NULL || mt->scale < QEAF_MT_ONE / 10 ? QEAF_MT_ONE / 10 : mt->scale;
}

static inline int32_t qeaf_mt_rotation_mdeg(const qeaf_mt_t *mt)
{
	return mt == NULL ? 0 : mt->rotation_mdeg;
}

/* Reset the accumulated pan / zoom / rotation while keeping fingers tracked. */
static inline void qeaf_mt_reset_transform(qeaf_mt_t *mt)
{
	if (mt == NULL)
		return;
	mt->pan_x = mt->pan_y = 0;
	mt->scale = QEAF_MT_ONE;
	mt->rotation_mdeg = 0;
	mt->have_geometry = 0;
}

/* Consume one queued tap, if any. Returns 1 when x/y were written. */
static inline int qeaf_mt_take_tap(qeaf_mt_t *mt, int32_t *x, int32_t *y)
{
	if (mt == NULL || mt->tap_count <= 0)
		return 0;
	if (x != NULL)
		*x = mt->tap_x;
	if (y != NULL)
		*y = mt->tap_y;
	mt->tap_count = 0;
	return 1;
}

/* Feed one input event. Returns 1 when the event changed touch state. */
static inline int qeaf_mt_feed(qeaf_mt_t *mt, const qeaf_input_event_t *event,
			       uint32_t now_ms)
{
	if (mt == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH)
		return 0;
	uint32_t id = event->code;
	int idx = qeaf_mt_find(mt, id);
	int old_count = mt->count;
	if (event->pressed) {
		if (idx < 0) {
			if (mt->count >= QEAF_MT_MAX_POINTERS)
				return 0;
			idx = mt->count++;
			qeaf_mt_pointer_t *p = &mt->ptr[idx];
			p->id = id;
			p->x = p->start_x = event->x;
			p->y = p->start_y = event->y;
			p->down_ms = now_ms;
			p->active = 1;
			if (mt->count > mt->max_count)
				mt->max_count = mt->count;
		} else {
			mt->ptr[idx].x = event->x;
			mt->ptr[idx].y = event->y;
		}
	} else {
		if (idx < 0)
			return 0;
		/* Single-finger tap: press and release at nearly the same place. */
		if (mt->count == 1 && mt->was_multi == 0) {
			const qeaf_mt_pointer_t *p = &mt->ptr[idx];
			int32_t dx = qeaf_mt_abs32(p->x - p->start_x);
			int32_t dy = qeaf_mt_abs32(p->y - p->start_y);
			if (dx <= QEAF_MT_TAP_SLOP && dy <= QEAF_MT_TAP_SLOP &&
			    now_ms >= p->down_ms &&
			    now_ms - p->down_ms <= QEAF_MT_TAP_MS) {
				mt->tap_x = p->x;
				mt->tap_y = p->y;
				mt->tap_count = 1;
			}
		}
		for (int i = idx; i + 1 < mt->count; i++)
			qeaf_mt_copy_ptr(&mt->ptr[i], &mt->ptr[i + 1]);
		mt->count--;
		mt->ptr[mt->count].active = 0;
	}
	mt->last_event_ms = now_ms;
	if (mt->count >= 2)
		mt->was_multi = 1;

	if (mt->count == 0) {
		mt->have_geometry = 0;
		mt->last_dist = 0;
		mt->last_angle = 0;
		mt->was_multi = 0;
		return 1;
	}

	int32_t cx, cy, dist, angle;
	qeaf_mt_geometry(mt, &cx, &cy, &dist, &angle);

	if (old_count == 0) {
		/* New gesture: start from clean transform accumulators. */
		mt->pan_x = mt->pan_y = 0;
		mt->scale = QEAF_MT_ONE;
		mt->rotation_mdeg = 0;
		mt->have_geometry = 0;
	} else if (mt->count != old_count) {
		/* A finger joined or left: keep the accumulated pan/scale/rotation
		 * but re-baseline the geometry so the change itself is not a jump. */
		mt->have_geometry = 0;
	}

	if (!mt->have_geometry) {
		mt->last_cx = cx;
		mt->last_cy = cy;
		mt->last_dist = dist;
		mt->last_angle = angle;
		mt->have_geometry = 1;
		return 1;
	}

	mt->pan_x += cx - mt->last_cx;
	mt->pan_y += cy - mt->last_cy;
	mt->last_cx = cx;
	mt->last_cy = cy;

	if (mt->count >= 2) {
		if (mt->last_dist > 0 && dist > 0)
			mt->scale = (int32_t)(((int64_t)mt->scale * dist) / mt->last_dist);
		mt->rotation_mdeg += qeaf_mt_wrap_mdeg(angle - mt->last_angle);
	}
	mt->last_dist = dist;
	mt->last_angle = angle;
	return 1;
}

#endif /* QEAF_MULTITOUCH_H */
