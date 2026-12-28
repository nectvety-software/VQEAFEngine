# Hello Rust QEAPP project

This freestanding ABI v6 scaffold includes the VQEAF responsive layout model
at `qeapp_sdk::responsive`. Use its `Config` and `Metrics` types to calculate
safe-area rectangles, adaptive grids, navigation mode and state-preserving
reflow. The C scaffold exposes the byte-identical `qeaf_responsive.h` API.

The `.vqg` package keeps the layout logic inside the app. The current app canvas is
720×1560 and ABI v2–v10 does not provide physical output size or system insets,
so a module must receive those metrics from its host before it can adapt to
rotation, external displays or IME changes.
