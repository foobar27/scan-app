# 11 — Packaging and Deployment

Type: grilling
Status: resolved

## Question

Decide how the C++23/Qt6 app is built, installed, and integrated on `sebastien-desktop`:

1. Build & install method (e.g., CMake install to `~/.local/bin` vs. local Arch `PKGBUILD` installed via `pacman -U`).
2. Autostart / session integration (e.g., systemd user service `scan-app.service` wanted by `graphical-session.target` starting minimized to tray to watch `scanbd` events, replacing `scan-to-paperless-session.service`).
3. How the `scanbd` side (`/etc/scanbd/scripts/scan-action.sh`) is updated in `/home/sebastien/dev/server` vs. this repo.

## Answer

- **Build & install**: Standard CMake install targets (binary, `.desktop` file, systemd user unit) **plus** a local Arch `PKGBUILD` for `makepkg -si`, so `pacman` tracks runtime dependencies (`ksanecore`, `qt6-base`, `tesseract`, `tesseract-data-{deu,fra,eng}`, `ghostscript`) while allowing fast `cmake --build` iteration during development.
- **Autostart & session integration**: Ship a systemd user unit `scan-app.service` (`WantedBy=graphical-session.target`) that launches `scan-app --background` minimized to the system tray to watch `/var/spool/scan-to-paperless/events/`, directly replacing `scan-to-paperless-session.service`.
- **`scanbd` action script ownership**: Keep `packaging/scan-action.sh` and the systemd unit in this repo; leave `/home/sebastien/dev/server` untouched until the app is tested and ready for cutover.
