# 10 — OCR and PDF/A Pipeline Design

Type: grilling
Status: resolved
Blocked by: 09

## Question

Based on [09 — Tesseract OCR and PDF/A Pipeline Research](09-tesseract-pdfa-pipeline-research.md), decide:

1. Which OCR + PDF/A generation pipeline to use (e.g., `tesseract` + Ghostscript vs. `libtesseract` in-process), target PDF/A conformance level (e.g., PDF/A-2b), OCR languages (`deu+fra+eng`), and image compression/DPI.
2. How background OCR + WebDAV upload runs after the user submits a document (e.g., background worker inside the app with tray/close-guard, or a detached systemd user worker/queue that survives closing the UI).

## Answer

- **Pipeline**: Orchestrate `tesseract` CLI (`pdf` output, one process per page with `OMP_THREAD_LIMIT=1`) followed by a single `gs -dPDFA=2 -sColorConversionStrategy=RGB -sDEVICE=pdfwrite -dPDFACompatibilityPolicy=1` pass via `QProcess` to merge pages and produce a valid **PDF/A-2b** with selectable text bounding boxes.
- **Languages & compression**: Default to `deu+fra+eng` with high-quality JPEG compression (~85–90 quality at 300 DPI) in the PDF/A-2b output.
- **Speculative background OCR while scanning**: Start per-page `tesseract` OCR in the background as soon as each page is scanned (without blocking the UI or further scanning); invalidate and re-run a page's OCR if the user rotates or rescans that page. On **Submit**, wait only for any remaining in-flight pages before running the Ghostscript PDF/A-2b merge and WebDAV upload.
- **Background lifecycle**: Single binary stays alive quietly in the background/system tray while submitted OCR + upload jobs are in flight (and while watching `scanbd` button events), so closing the main window never aborts running jobs.
