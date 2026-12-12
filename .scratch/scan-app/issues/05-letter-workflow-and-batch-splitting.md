# 05 — Letter Workflow and Batch Splitting

Type: grilling
Status: resolved

## Question

Design the letter scanning workflow and page-level error-fixing UX:

1. How does the user scan single-page and multi-page letters, and how do they split a scanned batch into multiple separate Paperless documents?
2. What exact page-level operations are supported (reorder, rotate 90°/180°, delete, insert/rescan a specific page, optional simple crop/deskew)?
3. What scan defaults (DPI, color mode, A4 bounds) should be fixed vs. quickly toggleable?

## Answer

- **Document & page organization**: Single thumbnail strip of scanned pages with explicit visual document dividers ("Split document before this page" / "Merge with previous document"). Each document group submits as its own PDF/A, with actions to submit an individual document or submit all.
- **Page-level operations**:
  - Drag-and-drop reordering (within and across document groups)
  - Rotate 90° left / 90° right / 180° (with keyboard shortcuts)
  - Delete page
  - Replace/rescan selected page in-place, and insert scan before/after selected page
- **Crop & deskew**: Skipped for v1 letters (full A4 flatbed + 90°/180° rotation is sufficient).
- **Scan defaults & controls**: Default to **Color, 300 DPI, full A4 (`216 × 297 mm`)**, with a compact toolbar toggle for Color/Grayscale and DPI (300 / 600); all other SANE options hidden.
