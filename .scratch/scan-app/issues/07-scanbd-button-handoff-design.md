# 07 — scanbd Button Handoff Design

Type: grilling
Status: resolved
Blocked by: 02, 04

## Question

Based on [02 — scanbd Hardware Button Integration Research](02-scanbd-hardware-button-integration-research.md) and [04 — App Architecture and Tech Stack](04-app-architecture-and-tech-stack.md), decide how the LiDE 400's physical buttons (`Auto`, `PDF`, `PDF Finish`) interact with the new app:

1. Does `scanbd` trigger the app directly (e.g., via D-Bus / single-instance IPC) to perform the scan, or does `scanbd` keep scanning into a spool that the app watches?
2. What should happen when a button is pressed while the app is closed vs. already open?
3. How do we preserve reliable `scanbd-unstick` behavior?

## Answer

- **Event-only `scan-action.sh`**: Replace `scan-to-paperless.py button` with a minimal `scan-action.sh` that writes a lightweight button event (`auto`, `pdf`, `finish`, with 1 s debounce) to `/var/spool/scan-to-paperless/events/` and exits immediately so `scanbd` releases USB. The new C++/Qt6 app owns all SANE scanning (no Python in the button path).
- **Launch / raise on button press**: A lightweight user-session watcher (or the app running in the background/tray) consumes spool events, launches or raises the app window, and immediately triggers the corresponding scan action.
- **Button mapping**:
  - `PDF`: scan and append a page to the current document.
  - `Auto`: start a new document (insert a document divider if pages already exist) and scan a page.
  - `PDF Finish`: focus/raise the app window for review and submission (no blind auto-submit).
- **`scanbd-unstick` safety**: Cache the configured/last-known SANE device (`net:localhost:pixma:...`) and never poll `sane_get_devices()`; rediscover only on explicit refresh or open failure. Always call `closeDevice()` when idle.
