# Scan App — Wayfinder Map

## Destination

A build-ready specification (`.scratch/scan-app/spec.md`) and locked technical decisions for a dedicated Arch Linux / KDE Plasma (Wayland) desktop scanning app that handles single-/multi-page and multi-document letters on a Canon CanoScan LiDE 400 (`sane-pixma` / `net` backend), integrates with existing `scanbd` hardware buttons (replacing Okular + kdialog), runs local background Tesseract OCR to produce searchable PDF/A files, and uploads them with unique filenames over WebDAV.

## Notes

- **Domain**: Desktop scanning app for `sebastien-desktop` (Arch Linux, KDE Plasma on Wayland).
- **Hardware**: Canon CanoScan LiDE 400 (A4 CIS flatbed, USB `04a9:1912`, `sane-pixma` via local `net` backend and `scanbd`).
- **Existing setup**: Scanner/scanbd setup documented in `/home/sebastien/dev/server/software/PaperlessNgx.md` and `/home/sebastien/dev/server/containers/scan-to-paperless.py`.
- **Standing constraints**:
  - **No Python** for the app implementation.
  - **Local background OCR → PDF/A**: After submitting a document, run Tesseract OCR in the background on this machine, embedding OCR bounding boxes into a searchable PDF/A.
  - **WebDAV delivery**: Upload the final PDF/A as a file with a unique filename via WebDAV (no direct Paperless-ngx API integration).
  - **Arch Linux / KDE Plasma (Wayland) only**: no cross-platform requirement.
- **Skills to consult**: `grilling` for HITL decision tickets.

## Decisions so far

<!-- one line per closed ticket: - [<closed ticket title>](link): <one-line gist of the answer> -->
- [02 — scanbd Hardware Button Integration Research](issues/02-scanbd-hardware-button-integration-research.md): Keep `scanbd`/`scanbm`/`scanbd-saned`/`scanbd-unstick` on the system side, scan via local `net` without polling `sane_get_devices()`, and replace `scan-to-paperless-session.service` (and optionally the Python button worker) with the new app receiving forwarded button events.
- [03 — Receipt Stitching Algorithm Research](issues/03-receipt-stitching-algorithm-research.md): Pre-deskew each segment (projection-profile variance), align with coarse-to-fine constrained 2D zero-mean NCC (`TM_CCOEFF_NORMED` in C++/OpenCV or pure-Rust), and hard-cut at the lowest-ink inter-line whitespace row (no feathering) for crisp Tesseract OCR.
- [01 — KSaneCore and SANE Stack Research](issues/01-ksanecore-and-sane-stack-research.md): Recommend C++/Qt6/Kirigami + `KSaneCore` (`26.12.0-1` in Arch `extra`) for native KDE/Wayland UX, async `QImage` scanning, and programmatic scan-window control, closing the SANE device between batches for `scanbd` compatibility (with `scanimage` via `QProcess` as a clean fallback).
- [04 — App Architecture and Tech Stack](issues/04-app-architecture-and-tech-stack.md): C++23 + Qt6 Widgets + `KSaneCore` behind a thin scanner interface with per-scan `closeDevice()` (and `scanimage` via `QProcess` as fallback); WebDAV transport (`QNetworkAccessManager` vs. `KIO`/`kio-fuse`) deferred to ticket 08.
- [05 — Letter Workflow and Batch Splitting](issues/05-letter-workflow-and-batch-splitting.md): Single thumbnail strip with document split/merge dividers; drag-and-drop reorder, 90°/180° rotate, delete, in-place rescan/insert; skip crop/deskew in v1; default Color, 300 DPI, full A4 with compact Color/Grayscale + DPI toolbar toggles.
- [07 — scanbd Button Handoff Design](issues/07-scanbd-button-handoff-design.md): Minimal `scan-action.sh` writes button events to spool and exits; app launches/raises on press (`PDF` appends page, `Auto` starts new doc + scans, `PDF Finish` focuses/raises for review); cache SANE device name and never poll `sane_get_devices()`.
- [08 — WebDAV Upload and Failure Handling](issues/08-paperless-upload-and-failure-handling.md): Upload via `QNetworkAccessManager` HTTP `PUT` using `~/.config/scan-app/webdav.conf` (`0600`), filename `scan-YYYY-MM-DD-HHMMSS-<4hex>.pdf`, desktop notifications on completion/failure, delete temps on success, move failed PDF/As to `~/Scans/failed/` with manual retry.
- [09 — Tesseract OCR and PDF/A Pipeline Research](issues/09-tesseract-pdfa-pipeline-research.md): Orchestrate `tesseract` CLI (`pdf` output, 1 process/page with `OMP_THREAD_LIMIT=1`) + `gs -dPDFA=2` via `QProcess`; all packages (`tesseract 5.5.5`, `deu/fra/eng`, `ghostscript 10.08.1`, `qpdf 12.4.3`) are already installed and verified to preserve selectable `GlyphLessFont` word bounding boxes in PDF/A-2b without rasterizing text.
- [10 — OCR and PDF/A Pipeline Design](issues/10-ocr-and-pdfa-pipeline-design.md): Run per-page `tesseract` CLI (`pdf`, `deu+fra+eng`, `OMP_THREAD_LIMIT=1`) speculatively in background as pages are scanned (re-running on rotate/rescan), merge + convert to PDF/A-2b via single `gs -dPDFA=2` pass on submit, and keep single binary alive in tray/background until queued jobs finish.
- [11 — Packaging and Deployment](issues/11-packaging-and-deployment.md): Standard CMake install targets plus local Arch `PKGBUILD` (`makepkg -si`), systemd user unit `scan-app.service` (`scan-app --background` in tray, replacing `scan-to-paperless-session.service`), and `packaging/scan-action.sh` in this repo (cutover in `/home/sebastien/dev/server` later).
- [12 — Assemble Final Specification](issues/12-assemble-spec.md): Synthesized all resolved v1 decisions into the build-ready specification at [spec.md](spec.md).

## Not yet specified

*(All fog graduated to tickets.)*

## Out of scope

- **Long receipt scanning & stitching** ([06 — Receipt Stitching and Cropping UX](issues/06-receipt-stitching-and-cropping-ux.md)): Deferred to a second release; will only be discussed once the first release (letters) is working.
- **Direct Paperless-ngx API integration & metadata editing**: Documents are uploaded as uniquely named PDF/A files over WebDAV instead of using the Paperless API.
- **Heavy image-enhancement suite**: Contrast/brightness/color-grading tools or full photo editing.
- **Cross-platform support**: Windows, macOS, or non-Linux/non-SANE backends.
- **Python implementation**: Explicitly ruled out.
