# 01 — KSaneCore and SANE Stack Research

Type: research
Status: resolved

## Question

Evaluate non-Python tech stack options for a KDE Plasma (Wayland) scanning app on Arch Linux talking to SANE (`sane-pixma` via the local `net` backend):

1. **C++ / Qt6 / KDE (`KSaneCore` / `libksane` / `KSaneWidget`)**: What is the current KF6/Qt6 packaging status on Arch Linux? Does `KSaneCore` expose programmatic scan area/windowing (needed for receipt width cropping), resolution/color mode control, and async scanning without blocking the UI? How does `KSaneWidget` compare to building a custom Qt6/Kirigami UI on top of `KSaneCore`?
2. **Rust (`sane-scan` / `libsane` FFI + GUI like `iced`, `egui`, `slint`, or `cxx-qt`)**: How mature are Rust SANE bindings and Wayland/KDE integration compared to C++/Qt6?
3. **`scanimage` subprocess wrapper**: Pros/cons vs. linking `libsane` / `KSaneCore` directly, especially regarding `scanbd` / `saned` (`net` backend) compatibility.

## Answer

### 1. C++ / Qt6 / KDE (`KSaneCore` vs `KSaneWidget` / `libksane`)

**Arch Linux packaging status** (verified via `pacman -Si` / `pacman -Q` on `sebastien-desktop`):
- `ksanecore` `26.12.0-1` (`extra`): Pure Qt6/KF6 (`qt6-base`, `ki18n`, `sane`), 328 KiB installed. Not currently installed, trivial `pacman -S ksanecore`.
- `libksane` `26.12.0-1` (`extra`): QtWidgets wrapper (`KSaneWidget`) over `ksanecore`, adds `kwidgetsaddons`, `ktextwidgets`, `kwallet`.
- `qt6-base` `6.12.1-1`, `kirigami` `6.32.0-1` (KF6), `sane` `1.4.0-4` (`libsane.so=1-64`), `gcc` `16.2.1`, `cmake` `4.5.1` are all **already installed**.
- `skanpage` `26.12.0-1` (`extra`) is KDE's own Kirigami + `KSaneCore` multi-page scanning app — a direct reference architecture for this stack.

**`KSaneCore` capabilities**:
- **Programmatic options & scan area**: `KSaneCore::Interface` exposes `getOption(KSaneCore::Interface::OptionName)` / `getOptionsList()` for standard SANE options: `TopLeftXOption`, `TopLeftYOption`, `BottomRightXOption`, `BottomRightYOption` (exact receipt width/height windowing in mm), `ResolutionOption`, `ColorModeOption`, `SourceOption`, etc. Options are `KSaneCore::Option*` with `setValue()`, `value()`, `minimumValue()`, `maximumValue()`, `valueList()`, and `valueChanged` signals.
- **Async scanning**: Runs SANE I/O on internal `QThread` workers (`startScan()`, `startPreviewScan()`, `stopScan()`), emitting `scannedImageReady(const QImage &)`, `scanProgress(int)`, `scanFinished(ScanStatus, QString)`, and `availableDevices(...)` — never blocks the Qt/Wayland UI thread.
- **`net` backend compatibility**: Links `libsane` directly, so it respects `SANE_CONFIG_DIR` (`/etc/sane.d`) and enumerates `net:localhost:pixma:...` devices transparently. **Important `scanbd` caveat**: keep the SANE device handle **closed** (`closeDevice()`) between scan batches (not held open while idle), otherwise `saned` holds the USB device and blocks `scanbd` from polling hardware buttons.

**`KSaneWidget` vs. custom Qt6/Kirigami UI on `KSaneCore`**:
- `KSaneWidget` (`libksane`, used by `skanlite`) is a rigid QtWidgets panel designed for generic single-image scanning with a built-in preview/crop canvas and raw SANE option tree. It fights custom workflows (multi-document batching, receipt stitching, preset-first UX).
- **Custom Qt6/Kirigami (or QtWidgets) UI on `KSaneCore`** gives full control over the UX (preset buttons for Letter / Receipt, live stitched-strip preview, multi-doc split/reorder, Paperless upload queue) while `KSaneCore` handles SANE threading, option typing, and `QImage` conversion.

### 2. Rust (`sane-scan` / `libsane` FFI + GUI toolkits)

- **SANE bindings**: Ecosystem is thin and mostly unmaintained/low-activity (`sane-scan` / `sane-sys` are thin `bindgen` wrappers around `libsane`). You end up writing your own async worker thread, SANE frame-to-image decoding (RGB/Gray/Lineart, 8/16-bit), and option-type marshaling — all of which `KSaneCore` already solves and maintains.
- **GUI & KDE/Wayland integration**:
  - `iced` / `egui`: Good Wayland support, but non-native look-and-feel on KDE Plasma (no Breeze styling, KIO/KDE portal polish, or native font/HiDPI parity without extra work).
  - `slint`: Polished native-ish UI and Qt backend option, but adds a DSL + commercial/GPL licensing considerations and still lacks `KSaneCore`.
  - `cxx-qt`: Bridges Rust logic to Qt6/Kirigami, giving native KDE UX, but adds significant build complexity (CMake + Cargo + `cxx-qt-build`) when C++20/Qt6 + `KSaneCore` is already native and direct.
- **Verdict**: Rust is viable if you strongly prefer Rust for image stitching/PDF logic, but for a KDE Plasma-only app talking to SANE, C++/Qt6 + `KSaneCore` has far less glue code and first-class KDE integration.

### 3. `scanimage` Subprocess Wrapper vs. Direct `libsane` / `KSaneCore`

| Aspect | `scanimage` subprocess | Direct `KSaneCore` / `libsane` |
| --- | --- | --- |
| **`scanbd` / `saned` safety** | **Naturally safe**: process exits immediately after each page, guaranteeing the `net` handle is released so `scanbd` can re-acquire USB. | Safe **only if** the app explicitly calls `closeDevice()` when idle (easy to enforce, but must be designed in). |
| **Scan speed / overhead** | Re-runs device discovery (`net:localhost:...`) and opens/closes `saned` per page (~0.5–1.5s overhead per page). | Fast consecutive pages within an active session; single device open per batch. |
| **Progress & cancellation** | Coarse (`--progress` stderr parsing); `SIGTERM`/`SIGKILL` can leave `saned` mid-transfer. | Clean `scanProgress(int)` signals and `sane_cancel` via `stopScan()`. |
| **Programmatic area / options** | Easy CLI flags (`-l`, `-t`, `-x`, `-y`, `--resolution`, `--mode`), already proven in `scan-to-paperless.py`. | Typed `KSaneCore::Option` API with min/max/list introspection and `QImage` output (no temp file / stdout parsing). |

### Recommendation

**Primary recommendation: C++20 + Qt6 / Kirigami + `KSaneCore`** (same architecture as KDE's `skanpage`).
- First-class Arch packaging (`ksanecore` `26.12.0-1`, `qt6-base`, `kirigami` already in `extra`).
- `KSaneCore` gives async scanning, `QImage` output, and programmatic scan-window/DPI/color control out of the box without `KSaneWidget`'s rigid UI.
- **Lifecycle rule for `scanbd`**: open the SANE device only during an active scan (or close it immediately after each page/batch finishes) so `scanbd` never stalls on hardware button polling.
- If `KSaneCore` + `net` + `scanbd` exhibits any session-locking quirks with `sane-pixma`, falling back to invoking `scanimage` from a `QProcess` worker behind the same C++ scanner interface is a clean escape hatch.

