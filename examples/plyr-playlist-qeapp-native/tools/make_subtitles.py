#!/usr/bin/env python3
"""Write the WebVTT subtitle side-cars for the Playlist Player demo clips.

Each clip has a Vietnamese and an English track (`clipN.vi.vtt` /
`clipN.en.vtt`) referenced through `qeaf_plyr_add_subtitle()`; the cue table in
`src/main.c` mirrors these timings so the QEAF ABI (no TTF/WebVTT parser in the
native runtime) can paint the active line as a `GOT_TEXT` caption event.

Run with any Python 3 (no third-party modules):

    python tools/make_subtitles.py
"""
from __future__ import annotations

import argparse
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
DEFAULT_OUT = PROJECT / "assets" / "media"

# (start_ms, vi, en) and total clip duration in milliseconds (frames * 1000 / fps).
TRACKS = {
    "clip1": (8000, [
        (0, "Mặt trời ló dạng sau rặng đảo.", "The sun rises behind the islands."),
        (2200, "Những tia nắng đầu ngày trải trên mặt biển.", "First light spreads across the sea."),
        (4500, "Sóng nhỏ lấp lánh như dát bạc.", "Small waves shimmer like silver."),
        (6800, "Một ngày mới bắt đầu thật yên bình.", "A calm new day begins."),
    ]),
    "clip2": (9000, [
        (0, "Thành phố lên đèn khi màn đêm buông xuống.", "The city lights up as night falls."),
        (2500, "Từng ô cửa sổ lần lượt sáng lên.", "Windows light up one by one."),
        (5200, "Một chiếc xe lướt qua con phố vắng.", "A car glides down the quiet street."),
        (7600, "Ánh trăng treo trên những toà tháp.", "The moon hangs over the towers."),
    ]),
    "clip3": (7000, [
        (0, "Buổi chiều trên đồi, nắng đổi màu thu.", "Autumn afternoon on the hill."),
        (2000, "Mây trôi chậm qua bầu trời vàng rực.", "Clouds drift across the golden sky."),
        (4200, "Lá rơi xoay tròn trong gió.", "Leaves spin down in the wind."),
        (6000, "Những rặng thông đứng lặng dưới nắng.", "Pine trees stand still in the sun."),
    ]),
}


def timestamp(ms: int) -> str:
    hours, rest = divmod(ms, 3_600_000)
    minutes, rest = divmod(rest, 60_000)
    seconds, millis = divmod(rest, 1000)
    return "%02d:%02d:%02d.%03d" % (hours, minutes, seconds, millis)


def build_vtt(duration_ms: int, cues: list[tuple[int, str, str]], index: int) -> str:
    lines = ["WEBVTT", ""]
    for number, (start, *_texts) in enumerate(cues, 1):
        end = cues[number][0] if number < len(cues) else duration_ms
        lines += [str(number), "%s --> %s" % (timestamp(start), timestamp(end)),
                  cues[number - 1][index], ""]
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate demo WebVTT subtitle tracks")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name, (duration_ms, cues) in TRACKS.items():
        for index, language in ((1, "vi"), (2, "en")):
            path = args.out / ("%s.%s.vtt" % (name, language))
            text = build_vtt(duration_ms, cues, index)
            path.write_text(text, encoding="utf-8", newline="\n")
            print("%s: %d cues, %d bytes" % (path.name, len(cues), len(text.encode("utf-8"))))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
