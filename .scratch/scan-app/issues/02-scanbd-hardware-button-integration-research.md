# 02 — scanbd Hardware Button Integration Research

Type: research
Status: resolved

## Question

Inspect `/home/sebastien/dev/server/containers/scan-to-paperless.py`, `apply-scanner.sh`, `scan-to-paperless-session.service`, and related `scanbd` / `scanbd-unstick` scripts in `/home/sebastien/dev/server/` to document:

1. How `scanbd` currently dispatches button presses (`Auto`, `PDF`, `PDF Finish`) and hands off to the logged-in KDE Wayland session.
2. What constraints `scanbd`, `scanbm`, `saned`, and `scanbd-unstick` impose on any app that scans through the local `net` backend (e.g., device listing triggering reopen, cgroup membership, spool permissions).
3. What parts of the existing `scan-to-paperless` scripts can be replaced cleanly by the new app vs. what must remain on the `scanbd` side.

## Answer

### 1. Current `scanbd` Button Dispatch & KDE Wayland Handoff

- **Button polling (`scanbd`)**: Runs as user `scanbd` (group `scanbd`, supplementary `scanner`) with `SANE_CONFIG_DIR=/etc/scanbd/sane.d` (`pixma` backend only). `scanner.d/lide400.conf` polls the `target` option on `^pixma.*` (`multiple_actions = true`, `timeout = 500` ms) for press edges (`0 -> N`): `copy` (`1`), `auto` (`2`), `send` (`3`), `pdf` (`5`), `finish` (`6`).
- **Async action script**: On a match, `scanbd` executes `/etc/scanbd/scripts/scan-action.sh` with `SCANBD_ACTION` and `SCANBD_VALUE`. Because `scanbd` holds the USB device open until the action script returns, `scan-action.sh` immediately spawns `setsid /usr/local/bin/scan-to-paperless.py button "$value"` in the background and exits `0`.
- **Button worker (`scanbd` user)**: Coordinates via `/var/spool/scan-to-paperless` (`2770`, `scanbd:scanbd`, plus ACL `u:sebastien:rwx`) using two `flock` lockfiles (`locks/state.lock`, `locks/scan.lock`) and a 1 s debounce (`state/debounce.json`):
  - `copy` / `send`: ignored.
  - `auto`: scans one A4 300 dpi color PDF via `scanimage` (`SANE_CONFIG_DIR=/etc/sane.d`, `net` backend) to `previews/<id>.pdf` and writes `previews/<id>.json` (`status: "pending"`, `kind: "auto"`).
  - `pdf`: if an open batch preview exists, marks it `"close_requested"`; scans one page to `batch/pages/<batch_id>-NNNN.pdf`, updates `batch/batch.json`, and enqueues a notification in `notifications/`.
  - `finish`: merges `batch/pages/*.pdf` with `pdfunite` into `previews/<id>.pdf`, writes `previews/<id>.json` (`status: "pending"`, `kind: "batch"`), and links `batch.preview_request_id`.
- **KDE Wayland session handoff**: `scan-to-paperless-session.service` (`WantedBy=graphical-session.target`) runs `scan-to-paperless.py session` as `sebastien` and polls the spool every `0.5 s`:
  - Drains `notifications/*.json` via `notify-send` and emits a 15-minute idle batch reminder.
  - Claims `pending` previews (`status: "open"`, records `session_pid`), launches an isolated `okular` (`DBUS_SESSION_BUS_ADDRESS` unset so closing it does not affect other Okular windows) plus `kdialog --yesnocancel` (`Send to Paperless` / `Discard` / `Close`).
  - Terminates Okular + dialog if `status == "close_requested"` (when `PDF` is pressed again), and otherwise spawns `scan-to-paperless.py decide <id> {send,discard,pending} --notify` to upload to Paperless (using `/etc/scan-to-paperless/paperless.env`) or save to `~/Scans/{pending,failed}`.

### 2. Constraints from `scanbd`, `scanbm`, `saned`, and `scanbd-unstick`

- **Mandatory `net` backend routing**: Desktop apps must use `/etc/sane.d` (`dll.conf` = `net` only, `net.conf` = `localhost`, `connect_timeout = 3`). Never open `pixma` directly while `scanbd` is running, and keep `ipp-usb` and `sane-airscan` uninstalled.
- **Every `saned` exit triggers a `scanbd` restart**: `scanbm.socket` (`MaxConnections=16`) pauses `scanbd` polling and execs `/usr/local/lib/scanbd-saned`, which forks `/usr/sbin/saned` and writes `/run/scan-to-paperless/reopen-requested` when `saned` exits (to work around stale LiDE 400 button reads after in-process reopen). `scanbd-reopen.path` then triggers `scanbd-unstick.service` -> `systemctl restart scanbd.service`.
  - **Do not poll `sane_get_devices()`**: Device listing opens and closes a `scanbm`/`saned` connection, triggering a `scanbd` restart each time. Discover on demand and cache the device name. (`MaxConnections=16` is configured specifically because listing + opening are back-to-back connections.)
  - **Cgroup & in-progress scan detection**: `scanbd-unstick.sh` defers restarting `scanbd` only while `scanbd` has direct child processes or `/sys/fs/cgroup/system.slice/scanbd.service/cgroup.procs` contains a process whose cmdline matches `scanimage` or `scan-to-paperless`.
    - Any long-lived worker spawned from `scan-action.sh` stays in `scanbd.service`'s cgroup even after `setsid` and will be killed by `systemctl restart scanbd.service` unless its cmdline matches that check (or it exits immediately after forwarding the event).
    - A desktop app scanning from the user session is outside `scanbd.service`'s cgroup; avoid leaving a stale `reopen-requested` stamp racing with a back-to-back `sane_open()` (e.g., after `sane_get_devices()`).
- **15 s stuck-poll watchdog**: `scanbd-unstick.timer` runs `scanbd-unstick.sh` every 15 s and inspects `/proc/<scanbd_pid>/task/*/wchan` for `nanosleep`, restarting `scanbd` if a USB button read hangs.
- **Permissions**:
  - `/var/spool/scan-to-paperless` is `2770` `scanbd:scanbd` (with ACL `u:sebastien:rwx`); shared files must be `0660`.
  - `/etc/scan-to-paperless/paperless.env` is `0640` `root:scanbd` (`sebastien` is in group `scanbd`), so the desktop app can read `PAPERLESS_URL` and `PAPERLESS_TOKEN` directly.
  - `/run/scan-to-paperless` is `0777` (via `scan-to-paperless.tmpfiles`) for `reopen-requested`.

### 3. What Can Be Replaced vs. What Must Remain on the `scanbd` Side

- **Must remain on the `scanbd` / system side**:
  - `scanbd.service`, `scanbm.socket` (`MaxConnections=16`), `scanbd.conf`, `scanner.d/lide400.conf`.
  - `/etc/sane.d/{dll.conf,net.conf}` (`net` -> `localhost`) and `/etc/scanbd/sane.d/{dll.conf,saned.conf,pixma.conf}` (`pixma`).
  - `99-lide400-scanbd.rules`, `dbus/scanbd-user.conf`, and `scan-to-paperless.tmpfiles`.
  - `/usr/local/lib/scanbd-saned`, `/usr/local/lib/scanbd-unstick.sh`, `scanbd-reopen.path`, `scanbd-unstick.{service,timer}`.
  - `/etc/scanbd/scripts/scan-action.sh` (must still return immediately so `scanbd` releases the USB device).
- **Can be replaced cleanly by the new app**:
  - `scan-to-paperless-session.service` and the entire `run_session` / Okular / `kdialog` / `decide` UI, notification, `~/Scans/{pending,failed}` fallback, `pdfunite` merging, and Paperless upload/polling logic in `scan-to-paperless.py`.
  - `scan-to-paperless.py button` can also be replaced by a minimal `scan-action.sh` that simply forwards the button event (`auto`, `pdf`, `finish`) to the desktop app (e.g., via a lightweight spool event file or IPC) and exits immediately—eliminating Python from the button path and keeping all SANE scanning, batching, stitching, preview, and Paperless upload inside the new app.
