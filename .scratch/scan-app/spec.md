# Scan App — v1 Specification

## 1. Overview & Scope

A dedicated Arch Linux / KDE Plasma (Wayland) desktop scanning application for `sebastien-desktop` driving a **Canon CanoScan LiDE 400** flatbed scanner (`sane-pixma` via local `net` backend and `scanbd`).

### In Scope (v1)
- Single-page letters, multi-page letters, and multi-document letter batches (splitting a batch of scanned pages into separate documents).
- Page-level error fixing: drag-and-drop reorder, 90°/180° rotation, delete, in-place rescan/replace, and insert before/after.
- Standalone GUI scanning **and** automatic launch/triggering from the LiDE 400's physical `scanbd` hardware buttons (`Auto`, `PDF`, `PDF Finish`), replacing `scan-to-paperless-session.service` (Okular + `kdialog`).
- Speculative local background **Tesseract OCR** (`deu+fra+eng`) with bounding boxes embedded into a searchable **PDF/A-2b** via Ghostscript.
- Background **WebDAV** HTTP `PUT` upload with unique filenames, desktop notifications, and local failure fallback (`~/Scans/failed/`).

### Out of Scope (v1)
- **Long receipt scanning & stitching**: Deferred to v2 (research already captured in `.scratch/scan-app/issues/03-receipt-stitching-algorithm-research.md`).
- **Direct Paperless-ngx API integration & metadata editing**: Replaced by WebDAV file upload.
- **Manual crop, auto-deskew, or image-enhancement suite** for letters.
- **Cross-platform support** (Linux / KDE Plasma Wayland only) and **Python** implementation.

---

## 2. Tech Stack & Architecture

- **Language & framework**: Modern stable **C++23** + **Qt 6 Widgets** (`qt6-base`, `Qt6::Widgets`, `Qt6::Network`, `gcc`, `cmake`).
- **SANE integration**: **`KSaneCore`** (`ksanecore` from Arch `extra`, not `KSaneWidget`) behind a thin C++ `ScannerBackend` interface.
  - Explicit device lifecycle: open the SANE device only during a scan and call `closeDevice()` immediately when idle so `scanbd` can resume polling hardware buttons.
  - Never poll `sane_get_devices()` (each `saned` exit writes `/run/scan-to-paperless/reopen-requested` and restarts `scanbd`). Cache the last-known device name (`net:localhost:pixma:...`) and rediscover only on explicit user refresh or open failure.
  - Keep `scanimage` via `QProcess` as a drop-in fallback implementation of `ScannerBackend` if `KSaneCore` + `net` + `scanbd` exhibits session-locking quirks.
- **Single-binary background lifecycle**: Runs as a single executable (`scan-app`). Supports `--background` (starts minimized to the system tray) and stays alive quietly in the tray while submitted OCR/upload jobs are in flight or while watching `scanbd` events, so closing the main window never aborts running jobs.

---

## 3. Letter Workflow & UI

- **Layout**:
  - **Toolbar**: Scan button, compact **Color / Grayscale** toggle, **DPI** selector (`300` / `600`), **Submit Document** / **Submit All** actions, and a subtle background-jobs status indicator.
  - **Defaults**: **Color**, **300 DPI**, full **A4** (`216 × 297 mm`); all other SANE options hidden.
  - **Thumbnail strip**: Flat vertical/horizontal sequence of scanned pages with explicit visual **document dividers** ("Split document before this page" / "Merge with previous document"). Each document group submits as its own PDF/A.
  - **Main preview**: Large view of the currently selected page.
- **Page-level operations** (with keyboard shortcuts):
  - Drag-and-drop reordering (within and across document groups).
  - Rotate 90° left / 90° right / 180°.
  - Delete page.
  - **Replace / Rescan** selected page in-place.
  - **Insert scan** before or after the selected page.

---

## 4. `scanbd` Hardware Button Integration

- **System side (remains on host)**: `scanbd.service`, `scanbm.socket` (`MaxConnections=16`), `/etc/sane.d/{dll.conf,net.conf}` (`net` -> `localhost`), `scanbd-saned`, `scanbd-unstick.{service,timer}`, `scanbd-reopen.path`, udev/D-Bus rules.
- **Event-only `scan-action.sh`** (`packaging/scan-action.sh`): Replaces `scan-to-paperless.py button` (eliminating Python from the button path). Writes a lightweight event file (`auto`, `pdf`, `finish`, with 1 s debounce) to `/var/spool/scan-to-paperless/events/` (mode `0660`, group `scanbd`) and exits immediately so `scanbd` releases the USB device.
- **App watcher**: `scan-app` (running in tray via `scan-app.service`) watches `/var/spool/scan-to-paperless/events/` (`QFileSystemWatcher` + fallback poll), consumes events, raises/shows the main window, and maps buttons as:
  - `PDF`: scan and append a page to the current document.
  - `Auto`: start a new document (insert a document divider if pages already exist) and scan a page.
  - `PDF Finish`: focus/raise the app window for review and submission (no blind auto-submit).

---

## 5. Speculative Background OCR & PDF/A-2b Pipeline

- **Per-page speculative OCR**: As soon as a page is scanned, immediately launch `tesseract` via `QProcess` in the background (non-blocking to UI and further scanning):
  - Command: `tesseract <page.png> <page_ocr_prefix> -l deu+fra+eng pdf` with `OMP_THREAD_LIMIT=1` in the process environment so multiple pages can OCR in parallel without CPU contention and can be cleanly cancelled via `QProcess::kill()`.
  - Produces a single-page PDF with an invisible `GlyphLessFont` CID TrueType layer preserving accurate per-word bounding boxes for copy-paste.
  - **Invalidation**: Rotating or rescanning a page cancels any in-flight OCR for that page and re-runs `tesseract` on the updated image. Deleting a page cancels and discards its OCR job.
- **PDF/A-2b merge & conversion on Submit**:
  - Wait only for any remaining in-flight per-page OCR jobs belonging to the submitted document.
  - Run a single Ghostscript pass via `QProcess` to merge all page PDFs in document order and convert to **PDF/A-2b** (preserving the embedded `GlyphLessFont` text layer without rasterizing it, using high-quality JPEG compression ~85–90 at 300 DPI):
    ```
    gs -dPDFA=2 -dBATCH -dNOPAUSE -sColorConversionStrategy=RGB \
       -sDEVICE=pdfwrite -dPDFACompatibilityPolicy=1 \
       -sOutputFile=<output.pdf> <page1.pdf> <page2.pdf> ...
    ```

---

## 6. WebDAV Delivery & Failure Handling

- **Transport**: Direct HTTP `PUT` via `Qt6::Network` (`QNetworkAccessManager`) with Basic/Bearer auth.
- **Configuration**: `~/.config/scan-app/webdav.conf` (mode `0600`) containing target WebDAV base URL and credentials.
- **Unique filename**: `scan-YYYY-MM-DD-HHMMSS-<4-hex-chars>.pdf` (e.g., `scan-2026-12-12-114605-a3f9.pdf`).
- **Notifications & fallback**:
  - Emit a desktop notification on upload success or failure (and display status in the app's background jobs list).
  - On **success**: delete local temporary page/OCR/PDF working files.
  - On **failure**: move the finished PDF/A-2b to `~/Scans/failed/`, notify the user, and allow manual retry from the app.

---

## 7. Packaging & Deployment

- **Build & install**: Standard CMake install targets (binary, `.desktop` entry, systemd user unit) **plus** a local Arch `PKGBUILD` for `makepkg -si` so `pacman` tracks runtime dependencies (`ksanecore`, `qt6-base`, `tesseract`, `tesseract-data-deu`, `tesseract-data-fra`, `tesseract-data-eng`, `ghostscript`) while allowing fast `cmake --build` iteration during development.
- **Session service**: `scan-app.service` (`WantedBy=graphical-session.target`) launching `scan-app --background`, replacing `scan-to-paperless-session.service`.
- **Cutover**: `packaging/scan-action.sh` and `packaging/scan-app.service` live in this repo; `/home/sebastien/dev/server` remains untouched until `scan-app` is tested and ready for cutover.
