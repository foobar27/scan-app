# 04 — App Architecture and Tech Stack

Type: grilling
Status: resolved
Blocked by: 01

## Question

Based on the findings from [01 — KSaneCore and SANE Stack Research](01-ksanecore-and-sane-stack-research.md), choose the implementation language (no Python), UI framework (e.g., C++ with Qt6 Widgets vs. QML/Kirigami, or Rust), and SANE integration layer (`KSaneCore` vs. `KSaneWidget` vs. direct `libsane` / `scanimage`).

## Answer

- **Language & framework**: Modern stable **C++23** + **Qt 6** (`gcc 16.2.1`, `qt6-base 6.12.1` on Arch Linux).
- **UI layer**: **Qt6 Widgets** (pure C++, native Breeze look on KDE Plasma, straightforward drag-and-drop thumbnail management and image preview).
- **SANE integration**: **`KSaneCore`** directly (not `KSaneWidget`) behind a thin scanner interface that explicitly calls `closeDevice()` after each scan so `scanbd` can continue polling hardware buttons, keeping `scanimage` via `QProcess` as a drop-in fallback if `sane-pixma` over `net` misbehaves.
- **Note for WebDAV**: Transport mechanism (`QNetworkAccessManager` HTTP `PUT` vs. `KIO` / `kio-fuse`) is deferred to [08 — WebDAV Upload and Failure Handling](08-paperless-upload-and-failure-handling.md).
