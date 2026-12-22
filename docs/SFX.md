# SFX: tổng hợp hiệu ứng âm thanh cho game

Thư viện `.vqe` `org.vqeafengine.sfx`:
`framework/application_api/qeaf_sfx.h`, header-only C11 freestanding.

Nguồn: `D:\noolechi\kawaiiak\src\8bit\sfxEngine.ts` (Kawaiiak, DSP thuần
TypeScript không cần Web Audio). Thư viện giữ mô hình và port sang số nguyên
Q16 để chạy trong QEN module.

## Đã port

| Thành phần | Kawaiiak | Bản QEAF |
| --- | --- | --- |
| Oscillator | square/saw/tri/sine + noise | cùng bộ, sine xấp xỉ parabol |
| Noise | mulberry32 theo seed | cùng thuật toán, tái lập bit |
| Glide | hàm mũ | tuyến tính trong `glide_ms` |
| Envelope | attack → hold → release mũ | attack/hold tuyến tính, release decay bậc một |
| Filter | RBJ biquad low/band/high | one-pole low/high/band xấp xỉ |
| DC block | R = 0.995 | R = 0.995 Q16 |
| Limiter | tanh | soft knee |
| Chuẩn hoá | sau decimate | sau khi mix |
| Sample rate | 48 kHz → 16 kHz Kaiser | 16 kHz trực tiếp |
| Xuất file | WAV PCM16 mono | WAV PCM16 mono |

**Không có audio sink trong ABI v9.** Thư viện render PCM vào buffer của app;
app phát qua OS audio service khi có.

## API

```c
qeaf_sfx_layer_t layer = qeaf_sfx_layer(
    QEAF_SFX_OSC_SQUARE, 988, 1319, 50,  /* osc, start, end, glide */
    1, 15, 70, 220);                     /* attack, hold, release, level */
qeaf_sfx_spec_t spec = qeaf_sfx_spec(140, 1, 24000);  /* len, normalize, peak */
spec.layers[0] = layer;
spec.count = 1;

static int16_t pcm[QEAF_SFX_RATE];
static int32_t mix[QEAF_SFX_RATE];
int32_t samples = qeaf_sfx_render(&spec, pcm, QEAF_SFX_RATE, mix);

static uint8_t wav[QEAF_SFX_RATE * 2 + 44];
int32_t bytes = qeaf_sfx_wav(pcm, samples, wav, sizeof(wav));
```

`mix` là scratch int32 do app cấp, cùng độ dài `capacity`.

## Preset

`qeaf_sfx_preset(index)` / `qeaf_sfx_preset_name(index)`, `QEAF_SFX_PRESET_COUNT = 8`:

| # | Tên | Đặc điểm |
| --- | --- | --- |
| 0 | click | square 2000→1200, rất ngắn |
| 1 | coin | square 988→1319 |
| 2 | jump | square 300→760 glide dài |
| 3 | laser | saw 1400→160 + high-pass |
| 4 | explosion | noise + low-pass |
| 5 | hit | noise + square, 2 layer |
| 6 | powerup | 3 triangle layer trễ 0/70/140 ms |
| 7 | chime | sine 880 + tri 1320, release dài |

## Cấu trúc

- `qeaf_sfx_layer_t`: osc, filter, freq start/end, glide, attack/hold/release,
  level 0..256, cutoff, delay, seed.
- `qeaf_sfx_spec_t`: tối đa 4 layer, length_ms, normalize, peak.
- `qeaf_sfx_state_t`: pha, tần số Q16, envelope, bộ lọc, DC block, RNG.
- `qeaf_sfx_render()`: mix layer (có delay) → peak → gain → soft clip → PCM16.
- `qeaf_sfx_wav()`: header 44 byte chuẩn, little-endian.

## Giới hạn

- Không phát âm thanh; chỉ tạo mẫu PCM.
- 16 kHz mono; không stereo, không sample ngoài.
- Filter là one-pole, không phải RBJ biquad.
- Không có pitch bend/arpeggio ngoài các layer preset.
- `mix` scratch và buffer đầu ra do app quản lý.

## Kiểm thử

`product/vqeafengine/test_sfx.py`: probe C kiểm noise tất định, dạng
oscillator, sine, envelope, 8 preset (peak chuẩn hoá, không im lặng), render
lặp bit-identical, DC mean ≈ 0, low-pass làm mượt (roughness giảm), header WAV
và lỗi capacity. Header compile freestanding cho `x86_64-linux-gnu` và
`aarch64-linux-musl` với `-Werror`.
