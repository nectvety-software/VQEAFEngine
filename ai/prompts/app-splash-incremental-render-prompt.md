# Prompt: splash + vẽ chia lát cho app/game QEAF

## Bối cảnh

Mở một QEAPP trên LinuxViolet thấy màn hình trắng vài giây rồi mới vào giao diện.
Nguyên nhân điển hình là `start()` (hoặc `on_input`) làm quá nhiều việc trước khi
trả về: dựng toàn bộ UI, decode asset lớn, đo font, vẽ cả màn hình trong một lần.
OS chỉ hiển thị surface trắng cho tới lần `blit_pixels` đầu tiên.

Ví dụ thật: `examples/fonts-showcase-qeapp-native` gọi `draw()` toàn bộ 6 thẻ +
panel trong `start()`, module arm64 ~6,7 MB và thư viện font nhúng blob base64
~6,4 MB được decode từng glyph bằng toán số nguyên. Trên host x86_64 lần chạy đầu
đã ~1 giây; trên điện thoại arm64 chậm hơn nhiều lần.

Mục tiêu của prompt này: **khung đầu tiên phải rẻ và có ngay**, phần nặng được
chia thành các bước nhỏ có ngân sách trong `on_tick`, UI hoàn thiện dần mà app
vẫn phản hồi. Áp dụng cho **mọi app/game QEAF**, không riêng Fonts Showcase.

## Hợp đồng bắt buộc

1. **First frame ≤ 100 ms trên thiết bị** (mục tiêu ≤ 50 ms): chỉ nền splash,
   tiêu đề, thanh tiến trình và vài primitive rẻ. Không decode font lớn, không
   đọc file lớn, không dựng danh sách dài.
2. **Mỗi tick ≤ 16 ms** (60 fps) hoặc ≤ 33 ms (30 fps) cho mọi công việc nền;
   dùng `now_ms()` của ABI v7+ để đo và dừng trước ngân sách.
3. **Không có vòng lặp không biên trong `create/start/on_input/on_tick`.**
   Không `sleep`/busy-wait (ABI không có sleep).
4. App cần tick để chia lát phải dùng **ABI v7+** (`on_tick`, `now_ms`). ABI v6
   không có tick: hoặc nâng ABI, hoặc giới hạn công việc theo số bước cố định
   mỗi lần input và ghi rõ lý do.
5. **Không cấp phát động.** Buffer là mảng static; dùng dirty-rect thay vì thêm
   framebuffer phụ nếu tốn bộ nhớ.
6. **Cache thứ đã tính:** độ đo chuỗi, số glyph thiếu, dữ liệu sector parse,
   texture sinh sẵn. Không decode lại mỗi frame.
7. Sau khi load xong, chỉ vẽ lại **vùng dirty** khi state đổi; không vẽ toàn
   màn hình mỗi touch.

## Kiến trúc: state machine + hàng đợi job

```c
#define LOAD_BUDGET_MS 8
#define JOB_STEPS_MAX  64

enum { PHASE_SPLASH = 0, PHASE_LOADING = 1, PHASE_READY = 2 };

typedef struct {
    const qeaf_app_api_v6 *api;
    const qeaf_app_api_v8 *v8;
    int phase;
    int job;              /* job đang chạy */
    int step;             /* bước trong job */
    int done_steps;
    int total_steps;
    uint32_t first_frame_ms;
    uint32_t started_ms;
    uint32_t ui_ready_ms;
    uint32_t dirty;       /* bitmask vùng cần vẽ lại */
} app_t;

static void draw_splash(app_t *a, int done, int total);  /* rẻ, primitive */
static void draw_ui(app_t *a);                           /* UI đầy đủ */
static int  job_step(app_t *a);   /* 1 bước nhỏ; trả 1 khi job xong */
static int  job_count(void);
```

`start()` chỉ đo giờ, vẽ splash và trả về:

```c
int start(void *handle)
{
    app_t *a = (app_t *)handle;
    a->started_ms = a->v8->now_ms();
    a->first_frame_ms = a->started_ms;
    draw_splash(a, 0, a->total_steps);
    return 0;
}
```

`on_tick()` chạy job trong ngân sách rồi mới vẽ lại phần đã đổi:

```c
int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    app_t *a = (app_t *)handle;
    (void)now_ms;
    (void)dt_ms;

    if(a->phase == PHASE_LOADING) {
        uint32_t t0 = a->v8->now_ms();
        int steps = 0;
        while(a->job < job_count() && steps < JOB_STEPS_MAX &&
              a->v8->now_ms() - t0 < LOAD_BUDGET_MS) {
            if(job_step(a)) {
                a->job++;
                a->step = 0;
            }
            a->done_steps++;
            steps++;
        }
        if(a->job >= job_count()) {
            a->phase = PHASE_READY;
            a->ui_ready_ms = a->v8->now_ms() - a->started_ms;
            draw_ui(a);
            return 0;
        }
        draw_splash(a, a->done_steps, a->total_steps);
        return 0;
    }

    if(a->phase == PHASE_READY && a->dirty != 0u) {
        draw_ui(a);
        a->dirty = 0u;
    }
    return 0;
}
```

Một job là một đơn vị nhỏ, không phải "vẽ 6 thẻ":

```c
static int job_step(app_t *a)
{
    switch(a->job) {
    case JOB_MEASURE_HEADER:  /* 1 chuỗi mỗi bước */
        return measure_header_step(a);
    case JOB_DRAW_CARD:       /* 1 thẻ mỗi bước */
        draw_family_card(a->step++);
        return a->step >= PAGE_SIZE;
    case JOB_DRAW_PANEL:
        return draw_panel_step(a);
    default:
        return 1;
    }
}
```

## Splash rẻ

- Nền đặc + tiêu đề bằng text 8×8 của ABI (không gọi thư viện font nặng).
- Thanh tiến trình: `fill_rounded_rect` nền + phần đã xong.
- Nếu cần chữ có dấu, chỉ vẽ một chuỗi ngắn đã đo sẵn, không đo lại mỗi tick.
- Log mốc: `first_frame_ms`, `load_ms`, `ui_ready_ms` để test và người dùng đọc.

## Áp dụng cho `fonts-showcase-qeapp-native`

1. `start()`: vẽ nền, header rẻ và thanh tiến trình; **không** gọi `draw()` đầy đủ.
2. Chuyển `draw()` thành các bước: header → từng thẻ family → page row → panel.
   Mỗi tick vẽ tối đa 1 thẻ hoặc 1 khối text lớn, đo bằng `now_ms()`.
3. Cache `qeaf_fonts_measure()` cho các chuỗi cố định (header, panel) vào mảng
   static; chỉ đo lại khi family/weight/size đổi.
4. Khi chọn family/weight/size: chỉ đánh dấu dirty thẻ đó + panel, không vẽ lại
   toàn bộ danh sách.
5. Test: snapshot 1 tick phải là splash khác UI cuối; sau đủ tick phải khớp
   snapshot trước đây; log `ui_ready_ms` dưới ngưỡng.
6. Nếu vẫn quá chậm: giảm số family nhúng, hoặc vẽ preview bằng bitmap thưa hơn,
   nhưng giữ chất lượng thẻ.

## Áp dụng cho game

- Splash + tiến trình cho: sinh texture/procedural art, parse map/level index,
  nạp asset, khởi tạo AI pool. Sector streaming giữ nguyên kiểu LRU, nhưng
  splash hiển thị trước khi parse sector đầu.
- Trong game loop: giữ ngân sách frame; việc nền (load sector, sinh animation)
  chạy theo job, không chặn vẽ.
- Không parse toàn bộ level trước `start()`.

## Kiểm thử và bằng chứng

Host headless (xem `examples/*/tests`):

```python
def test_first_frame_is_splash(self):
    log, _, splash = self.run_app("splash", ticks=1)
    self.assertIn("first_frame_ms", log)
    _, _, final = self.run_app("final", ticks=120)
    self.assertNotEqual(hash(splash), hash(final))
    self.assertLess(self.stat(log, "ui_ready_ms"), 2000)
```

Bắt buộc:

- Snapshot tick 1 khác snapshot UI cuối.
- Snapshot UI cuối khớp hash cũ (không đổi giao diện).
- `ui_ready_ms` và `first_frame_ms` có trong log và dưới ngưỡng.
- Trên thiết bị: mở app không còn trắng quá ~300 ms; đo bằng log và ảnh chụp.

## Quy trình phát triển app/game sau này

1. **Trước khi code:** xác định thiết bị đích (arm64), ngân sách first frame,
   tick budget và kích thước asset lớn nhất.
2. **Ngày đầu tiên:** dựng skeleton có splash + job queue + dirty rect, chưa cần
   tính năng. Mọi màn hình mới đều đi qua khung này.
3. **Mỗi tính năng:** chia thành job nhỏ, mỗi job đo được thời gian; không viết
   hàm "init tất cả".
4. **Mỗi lần thêm asset/font/level:** kiểm tra kích thước module, tốc độ decode
   trên thiết bị, và bổ sung cache nếu cần.
5. **Trước khi merge:** chạy test host (snapshot, ticks), đo trên máy thật, cập
   nhật README/CHANGELOG với số đo thật.
6. **Định nghĩa hoàn thành:** first frame rẻ, UI cuối khớp hash cũ, không có tác
   vụ đồng bộ quá ngân sách, log có số đo, tài liệu ghi ngưỡng và giới hạn.

## Không được làm

- Vẽ toàn bộ UI trong `start()` rồi mới trả về.
- Decode font/ảnh lớn mỗi frame hoặc mỗi glyph mà không cache.
- Vòng `while` không có giới hạn bước/giờ trong callback.
- Giả vờ đã chia lát nhưng thực chất vẫn làm hết trong một tick.
- Báo PASS khi chưa đo trên thiết bị hoặc chưa so snapshot.
