# Multi-touch Demo — `qeaf_multitouch.h`

Demo dùng thư viện multi-touch header-only: theo dõi tối đa 10 ngón bằng
`qeaf_input_event_t.code` làm pointer id, nhận diện pan một ngón, pinch scale
và xoay hai ngón, cùng tap một ngón.

## Build và chạy

```powershell
python sdk\cli\qeaf.py build examples\multitouch-qeapp-native --config release --target x86_64
.\build\qeapp-simulator\qeaf-sim.exe `
  examples\multitouch-qeapp-native\build\releases\vqeaf-multitouch-x86_64.vqg `
  --device violet `
  --touches "300,900,1,1;780,900,1,2;900,900,1,2;900,1500,1,2;900,900,0,2;300,900,0,1;540,1170,1,0;540,1170,0,0"
```

Màn hình hiển thị số pointer, pan, scale %, góc xoay và các ô màu tại vị trí
từng ngón. Log in `MT n=... pan=... scale=... rot=... in=<pointer>:down/up` và
`MT tap x,y`.

Xem [docs/MULTITOUCH.md](../../docs/MULTITOUCH.md).
