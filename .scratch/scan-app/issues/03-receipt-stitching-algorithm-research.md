# 03 — Receipt Stitching Algorithm Research

Type: research
Status: resolved

## Question

Research practical 1D vertical strip stitching techniques for overlapping flatbed thermal receipt scans (fixed horizontal edge against the glass, ~2–5 cm vertical overlap, avoiding full panorama stitchers that mis-match similar text lines):

1. What lightweight algorithms work best in C++ or Rust (e.g., 1D normalized cross-correlation / template matching on strip bands, OpenCV `matchTemplate`, or phase correlation)?
2. How should small horizontal drift or slight skew between segments be handled?
3. What seam-blending approach (hard cut at best-match row vs. linear feathering) keeps thermal receipt text crisp for Paperless-ngx Tesseract OCR?

## Answer

### 1. Best Lightweight Algorithm: Coarse-to-Fine Constrained 2D NCC

Full panorama stitchers (SIFT/ORB + RANSAC + homography) are a poor fit for thermal receipts: repetitive text lines, dashed separators, and uniform price columns cause frequent feature mismatches, and projective warps degrade OCR.

Instead, use **coarse-to-fine 2D zero-mean Normalized Cross-Correlation (NCC)** over a tightly constrained horizontal window (quasi-1D strip matching):

- **Template & search windows (at 300 DPI)**:
  - Crop both segments horizontally to the detected receipt width (e.g., 58 mm or 80 mm).
  - Extract a **template band** near the bottom of segment \(A\): height ~1.5–2.5 cm (~180–300 px), inset ~3–5 mm from the bottom edge to avoid lid/shadow artifacts.
  - Search within the top ~6–8 cm (~700–950 px) of segment \(B\), constraining horizontal shift \(\Delta x\) to \(\pm 3\text{–}5\text{ mm}\) (\(\pm 35\text{–}60\text{ px}\)) since the receipt rides against the flatbed edge.
- **Coarse-to-fine search**:
  1. Downsample both strips 4x (~75 DPI) and run zero-mean NCC (`TM_CCOEFF_NORMED`) over the constrained \((\Delta x, \Delta y)\) range.
  2. Refine at full 300 DPI in a \(\pm 8\text{ px}\) window around the coarse peak.
- **Why zero-mean 2D NCC beats alternatives**:
  - **vs. pure 1D row-projection**: 1D horizontal averages lose character geometry and confuse lines with similar ink density; constrained 2D NCC preserves full glyph structure while still running in a few milliseconds.
  - **vs. SSD/SAD**: Zero-mean NCC is invariant to slight brightness/contrast drift between CIS scan passes.
  - **vs. 2D FFT phase correlation**: Phase correlation (`cv::phaseCorrelate` / `rustfft`) is fast and sub-pixel accurate for equal-sized windows, but struggles with small (~10–25%) partial overlaps and periodic text-line spacing; it also lacks NCC's intuitive `[0, 1]` confidence score.
- **Confidence & ambiguity guard**:
  - If peak NCC `< 0.70` or the second-best non-adjacent peak is within `0.05` of the best (e.g., a dashed separator line), automatically shift the template band upward in \(A\) to a higher-variance text region; if still ambiguous, expose a manual vertical-offset nudge in the UI.
- **Library choices**:
  - **C++**: `cv::matchTemplate(..., cv::TM_CCOEFF_NORMED)` (SIMD/FFT-accelerated, standard Arch `opencv` package).
  - **Rust**: Pure-Rust coarse-to-fine zero-mean NCC on `image::GrayImage` (or `imageproc::template_matching::match_template` with `CrossCorrelationNormalized`) avoids heavy C++ OpenCV bindings.

### 2. Handling Horizontal Drift & Slight Skew

- **Horizontal drift (\(\Delta x\))**: Handled directly by the constrained 2D NCC search (\(\Delta x \in [-\delta_x, +\delta_x]\)). Shift segment \(B\) by \(\Delta x\) when compositing and pad any tiny uncovered edge with the estimated paper background color (or crop to the common receipt width).
- **Slight skew (\(\Delta \theta\), typically \(\pm 0.5^\circ\text{–}2^\circ\))**:
  - Even \(1^\circ\) of skew across an 80 mm receipt introduces ~1.4 mm (~17 px at 300 DPI) of vertical error from left to right.
  - **Pre-stitch per-segment deskew**: Deskew each segment independently to \(0^\circ\) before matching by maximizing the variance of horizontal projection profiles (row ink sums) over \(\theta \in [-3^\circ, +3^\circ]\) in \(0.1^\circ\) steps on a 4x-downsampled grayscale copy (or by fitting a line to the paper-vs-background edge). Rotate the full-res segment with bicubic/Lanczos interpolation.
  - After per-segment deskew, residual relative skew is typically `< 0.1°` (< 1.5 px across 80 mm), which is negligible.

### 3. Seam Blending for Paperless-ngx / Tesseract OCR

- **Use a hard cut at an inter-line whitespace row — avoid linear feathering.**
- **Why feathering hurts OCR**: Even a 1–2 px alignment error or slight thermal paper curl causes linear alpha blending to produce ghosted/double-edged strokes and lowered local contrast, which degrades Tesseract's binarization and character segmentation.
- **Whitespace-aware hard cut**:
  1. Given the matched overlap \([y_{\text{start}}, y_{\text{end}}]\), compute row-wise ink density (e.g., sum of `255 - gray`) across the middle ~60% of the overlap.
  2. Pick the row \(y^*\) with the **minimum ink density** (an inter-line whitespace gutter) and perform a clean hard cut: rows `< y*` from \(A\), rows `>= y*` from \(B\). Every glyph stays 100% untouched from a single scan pass.
  3. **Fallback for continuous graphics/barcodes**: If no low-ink row exists across the overlap, cut at the row minimizing `|A(y) - B(y)|` (lowest pixel difference) with at most a 3–5 px feather.
