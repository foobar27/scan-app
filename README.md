# Scan App

Desktop letter scanner for Arch Linux / KDE Plasma (Wayland) driving a **Canon CanoScan LiDE 400** (`sane-pixma` via the local `net` backend and `scanbd`).

Scan single-page or multi-page letters, split a batch into documents, OCR in the background, merge to **PDF/A-2b**, and upload over WebDAV.

## Features

- Scan, Color/Grayscale, 300 or 600 DPI, full A4 (`216 × 297 mm`)
- Thumbnail strip with document split/merge, drag-and-drop reorder
- Rotate 90°/180°, delete, replace/rescan, insert before/after
- Speculative Tesseract OCR (`deu+fra+eng`) as soon as each page is saved
- Ghostscript PDF/A-2b merge on Submit (selectable `GlyphLessFont` text layer)
- WebDAV HTTP `PUT` with desktop notifications and `~/Scans/failed/` fallback
- System tray + single-instance (`scan-app --background`)
- LiDE 400 hardware buttons via `scanbd` event files (`PDF`, `Auto`, `PDF Finish`)

Out of scope for v1: receipt stitching, Paperless-ngx API, crop/deskew.

## Requirements

Runtime:

- `ksanecore`, `qt6-base`
- `tesseract`, `tesseract-data-deu`, `tesseract-data-fra`, `tesseract-data-eng`
- `ghostscript`
- `sane` (`scanimage`) for the default scanner backend

Build:

- `cmake`, `ninja`, `gcc` (C++23)

The scanner must be reached as `net:localhost:pixma:...`. Keep `SANE_CONFIG_DIR=/etc/sane.d` (the app sets this at startup) so libsane never opens USB `pixma` while `scanbd` owns the device.

## Development

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Run from the build tree:

```bash
./build/scan-app
./build/scan-app --background
SCAN_APP_SCAN_BACKEND=fake ./build/scan-app   # no scanner required
```

## Install (Arch)

```bash
makepkg -si
systemctl --user daemon-reload
systemctl --user enable --now scan-app.service
```

The package installs:

| Path | Role |
| --- | --- |
| `/usr/bin/scan-app` | Application |
| `/usr/share/applications/scan-app.desktop` | Launcher (raises the tray instance) |
| `/usr/lib/systemd/user/scan-app.service` | Tray + `scanbd` watcher (`--background`) |
| `/usr/share/scan-app/scan-action.sh` | Event-only button script (not installed into `/etc/scanbd`) |

## Configuration

### WebDAV

`~/.config/scan-app/webdav.conf` must be mode **`0600`**. Group- or world-readable files are refused; the PDF is then saved to `~/Scans/failed/`.

```ini
base_url=https://nextcloud.example/remote.php/dav/files/user/Scan inbox
auth=basic
username=user
password=app-password
```

Bearer auth:

```ini
base_url=https://dav.example/scans
auth=bearer
token=...
```

The folder in `base_url` must already exist. Uploads are `PUT` to `base_url/scan-YYYY-MM-DD-HHMMSS-<4hex>.pdf` (local time). Use a Nextcloud **app password**, not the account password.

### Scanner device

Last-used device is cached in `~/.config/scan-app/scan-app.conf`. Discovery (`scanimage -L` / KSaneCore `reloadDevicesList`) runs only on **Refresh Scanner** or a failed open — never on startup.

Override with `SCAN_DEVICE=net:localhost:pixma:...`.

### Environment

| Variable | Effect |
| --- | --- |
| `SCAN_APP_SCAN_BACKEND=fake` | Synthetic A4 pages (UI testing) |
| `SCAN_APP_SCAN_BACKEND=ksanecore` | In-process KSaneCore (see below) |
| `SCAN_DEVICE` | Force SANE device name |
| `SCAN_APP_EVENTS_DIR` | Override `/var/spool/scan-to-paperless/events` |

Default scanner backend is **`scanimage`**. Each page is a short-lived process that calls `sane_exit()`, so `saned` exits and `scanbd` can poll hardware buttons again. KSaneCore keeps `sane_init()` for the process lifetime (holding the `net` socket) and crashes if `Interface` is destroyed and recreated, so it is not the default.

## Usage

Toolbar: **Scan**, Color/Grayscale, 300/600 DPI, **Submit Document**, **Submit All**, **Refresh Scanner**, jobs indicator (toggles the Background Jobs dock).

Page shortcuts:

- `Ctrl+[` / `Ctrl+]` — rotate 90° left / right
- `Ctrl+Shift+R` — rotate 180°
- `Delete` — delete page

Submit waits for that document’s OCR, runs one Ghostscript PDF/A-2b pass, then uploads. On HTTP 2xx, working files are deleted. On any failure (including missing/insecure `webdav.conf`), the PDF moves to `~/Scans/failed/` and appears in the jobs dock with **Retry**. Closing the window hides it; in-flight jobs keep running in the tray.

## Hardware buttons (`scanbd`)

`scanbd` must stay running (`scanbd.service`, `scanbm.socket`, `scanbd-unstick`). Only the user session service and button script are replaced.

1. Stop the old Okular session helper:

   ```bash
   systemctl --user disable --now scan-to-paperless-session.service
   systemctl --user enable --now scan-app.service
   ```

2. Install the event-only script and events directory:

   ```bash
   sudo cp -a /etc/scanbd/scripts/scan-action.sh /etc/scanbd/scripts/scan-action.sh.bak
   sudo install -m 0755 /usr/share/scan-app/scan-action.sh /etc/scanbd/scripts/scan-action.sh
   sudo install -d -o scanbd -g scanbd -m 2770 /var/spool/scan-to-paperless/events
   ```

   No `scanbd` restart is required; it runs the script on each press.

Button mapping:

| Button | Action |
| --- | --- |
| **PDF** | Show window, scan, append to the current document |
| **Auto** | Show window, start a new document (if pages exist), scan |
| **PDF Finish** | Raise window for review (does not submit) |
| Copy / Send | Ignored |

The script writes a `0660` file under `/var/spool/scan-to-paperless/events/` (1 s debounce) and exits immediately so `scanbd` releases USB. `scan-app` watches that directory.

Rollback:

```bash
sudo mv /etc/scanbd/scripts/scan-action.sh.bak /etc/scanbd/scripts/scan-action.sh
systemctl --user disable --now scan-app.service
systemctl --user enable --now scan-to-paperless-session.service
```
