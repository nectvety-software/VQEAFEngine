# Furry Guardian — native QEAPP port (vertical slice)

Port của `D:\Program\android\gameapk\furry_guardian` sang QEAPP native ABI v6,
dùng `qeaf_game3d.h`. Đây là **reimplementation**, không phải chuyển APK tự động.

## Đã port

- guardian di chuyển bằng joystick analog;
- wave spawn, enemy AI tiến về core;
- attack radius, damage, kill, coin/meat;
- guardian HP + core HP;
- gate mesh (box) và guardian/enemy billboards;
- visual SFX particle khi đánh trúng;
- HUD Material: wave/coins/meat/kills, hai thanh HP;
- joystick + nút ATTACK.

## Không port được nguyên trạng

Game gốc là WebView + Three.js/WebGL + DOM/CSS + WebAudio + Start.io ads.
ABI v6 không có WebView/JS/WebGL/audio/ads. Vì vậy:

- GLB `reference_guardian_v2.glb` không load runtime; guardian/enemy là sprite
  RGB565 procedural, gate là box mesh;
- HUD CSS được thay bằng `qeaf_material`;
- WebAudio thay bằng particle visual SFX;
- Start.io rewarded ads bị bỏ; reward flow native có thể thêm sau;
- không có scene graph/asset loader của Three.js.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\furry-guardian-qeapp-native --config release
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\furry-guardian-qeapp-native --target x86_64 --config release
```

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\furry-guardian-qeapp-native\tests\test_project.py -v
```

Test kiểm:

- arm64 module `arch=1`, ABI 6;
- start wave 1/core 100;
- 3D viewport có pixel khác nền;
- joystick tiến + hai lần ATTACK → hit/kill/coin;
- source native, không có WebView/GLTFLoader/AudioContext/StartApp.

## Giới hạn vertical slice

- Một scene, một loại enemy, chưa có đủ 3 lane/camp economy như bản JS;
- chưa có model/animation GLB, chưa có WebAudio;
- chưa có reward ads hoặc persistence;
- module dùng software renderer, không có shader/WebGL.

Muốn parity đầy đủ, port tiếp `guardian.js`, `world.js`, `units.js` sang C và
chuyển mesh/animation thành dữ liệu C hoặc procedural art.
