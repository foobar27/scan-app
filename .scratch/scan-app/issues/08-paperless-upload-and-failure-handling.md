# 08 — WebDAV Upload and Failure Handling

Type: grilling
Status: resolved

## Question

Decide the WebDAV delivery lifecycle for finished PDF/A documents:

1. Which WebDAV transport should we use (`QNetworkAccessManager` HTTP `PUT` vs. `KIO` / `kio-fuse` mount), and how should the target URL and credentials be configured/stored (e.g., env/config file, KWallet/Secret Service)?
2. What unique filename convention should be used (e.g., timestamp + short UUID/hash, `scan-YYYY-MM-DD-HHMMSS-<id>.pdf`)?
3. How should background upload progress, completion notifications, and failure retries/local fallback (`~/Scans/pending`, `~/Scans/failed`) work?

## Answer

- **Transport**: Direct HTTP `PUT` via `Qt6::Network` (`QNetworkAccessManager`), giving zero extra dependencies, headless background-worker safety, and exact HTTP status reporting.
- **Configuration**: `~/.config/scan-app/webdav.conf` (mode `0600`) storing the target WebDAV base URL and credentials (matching the existing `~/.config/paperless.env` pattern without keyring unlock prompts).
- **Unique filename**: `scan-YYYY-MM-DD-HHMMSS-<4-hex-chars>.pdf` (sortable timestamp + 4 random hex chars to prevent collisions on multi-document submissions).
- **Progress, notifications & failure fallback**: Emit a desktop notification on upload success or failure (and reflect status in the app's background jobs list if open). Delete temporary working files on success; on failure, move the finished PDF/A to `~/Scans/failed/` and allow manual retry from the app.
