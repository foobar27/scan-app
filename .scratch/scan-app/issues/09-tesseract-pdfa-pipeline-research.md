# 09 — Tesseract OCR and PDF/A Pipeline Research

Type: research
Status: resolved

## Question

Research non-Python approaches on Arch Linux to run Tesseract OCR in the background on scanned page images, embed the OCR bounding boxes as a selectable text layer, and output a valid **PDF/A** (e.g., PDF/A-2b):

1. **Tesseract CLI (`tesseract ... pdf`) + Ghostscript (`gs -dPDFA=2`)**: Does Tesseract's native PDF renderer embed accurate word/character bounding boxes for copy-paste, and what does Ghostscript need to convert it cleanly to PDF/A-2b without rasterizing the text layer?
2. **C++ library approach (`libtesseract` + `libleptonica` + PDF writer like `podofo`/`qpdf`/`cairo`/Ghostscript)**: Pros/cons vs. orchestrating `tesseract` + `gs` CLI tools from C++/Qt (`QProcess`).
3. **Arch Linux packaging**: Check availability of `tesseract`, `tesseract-data-{deu,fra,eng}`, `ghostscript`, `qpdf`, etc. on this machine.

## Answer

### Recommendation

Orchestrate **`tesseract` CLI (`pdf` output) + `gs` (`-dPDFA=2`) via `QProcess`** in the background worker. Both steps are already installed on `sebastien-desktop`, empirically verified end-to-end, preserve accurate selectable word bounding boxes without rasterizing the text layer, and avoid `libtesseract` ABI/locale/cancellation hazards in a Qt6 app.

### 1. Tesseract CLI + Ghostscript PDF/A-2b (Verified End-to-End)

- **Tesseract PDF renderer (`tesseract <input> <outbase> -l deu+fra+eng pdf`)**:
  - Embeds an invisible text layer using `GlyphLessFont` (embedded CID TrueType, `Identity-H` + `ToUnicode` CMap) with accurate per-word bounding boxes (verified with `pdftotext -bbox`).
  - Supports multi-page output natively by passing a text file listing page image paths, or per-page single PDFs for parallel OCR.
- **Ghostscript PDF/A-2b conversion**:
  ```sh
  gs -q -dPDFA=2 -dBATCH -dNOPAUSE \
    -sColorConversionStrategy=RGB \
    -sDEVICE=pdfwrite \
    -dPDFACompatibilityPolicy=1 \
    -sOutputFile=output_pdfa.pdf \
    page1.pdf page2.pdf ...
  ```
  - Ghostscript `10.08.1` embeds its built-in sRGB ICC OutputIntent and XMP metadata (`pdfaid:part="2"`, `pdfaid:conformance="B"`) without needing a custom `PDFA_def.ps` or external ICC profile path.
  - **Text layer preserved intact (not rasterized)**: verified via `pdffonts` (`NPTSWA+GlyphLessFont`, embedded & subsetted CID TrueType with Unicode map), `pdfimages -list` (300 DPI RGB page image preserved), `pdftotext -bbox` (all word bounding boxes preserved), and `qpdf --check` (no syntax/stream errors).
  - Ghostscript accepts multiple input PDFs directly, so per-page `tesseract` outputs can be merged and converted to PDF/A-2b in a single `gs` pass (`qpdf` is not strictly required, though available if needed).

### 2. CLI (`QProcess`) vs. C++ Library (`libtesseract` `TessPDFRenderer`)

| Aspect | `QProcess` (`tesseract` + `gs`) | `libtesseract` (`TessPDFRenderer`) + `gs` |
|---|---|---|
| **OCR & PDF output** | Identical (CLI wraps `TessPDFRenderer`) | Identical |
| **Crash / leak isolation** | Process-isolated; `QProcess::kill()` gives instant cancellation | In-process; harder to cancel mid-page cleanly |
| **Locale safety** | Safe (isolated child env) | `libtesseract` requires `LC_NUMERIC=C`, which conflicts with Qt's system locale |
| **Parallelism & progress** | Easy: run 1 `tesseract` per page with `OMP_THREAD_LIMIT=1`, report per-page progress, then single `gs` pass | Requires a pool of `TessBaseAPI` instances (not thread-safe per instance) |
| **Build / ABI coupling** | Zero extra link deps | Links `libtesseract` + `libleptonica` (`pkg-config` 5.5.5 / 1.87.0 available) |

Since background jobs already stage scanned pages to disk, `QProcess` is strictly simpler and safer.

### 3. Arch Linux Packaging on `sebastien-desktop`

All required packages are already installed from official Arch repos:
- `tesseract 5.5.5-1` (`tesseract-data-deu 2:4.1.0-5`, `tesseract-data-fra 2:4.1.0-5`, `tesseract-data-eng 2:4.1.0-5`, plus `osd`)
- `ghostscript 10.08.1-1`
- `qpdf 12.4.3-1`
- `poppler 26.11.0-1` (`pdftotext`, `pdfinfo`, `pdffonts`, `pdfimages`)
- (`verapdf` is not installed; optional AUR package if strict veraPDF validation is desired during testing.)
