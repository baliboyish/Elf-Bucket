# Elf Bucket

*Every ELF on your PS5, one bucket.*

![Elf Bucket UI](docs/preview.png)

![Elf Bucket running on a PS5](docs/screenshot-ps5.jpg)

*Elf Bucket open in the PS5 browser, straight from the Media tab icon.*

Payload Manager and the HEN Toolbox each keep their own ELF drawer.
The same payload can sit in both drawers, at different versions, and
neither drawer tells you whether the other copy is already running.
Elf Bucket empties both drawers into one bucket: every ELF it finds,
grouped with its sibling copies, with an honest running status.

## What it does

- **Finds your ELFs for you** — in Payload Manager, in the HEN
  Toolbox, and in payload folders on a USB HDD. No uploading, no
  moving files around.
- **Groups duplicates as siblings** — two copies of the same payload
  become one family card, even if their versions differ. A version
  difference is a gentle note, never an error.
- **Honest status** — if Elf Bucket cannot detect a payload running,
  it says `NOT DETECTED`. It never invents a running state, and a
  guess is always labelled as a guess.
- **Start / stop from one place** — start any copy, stop daemon
  payloads, and if a sibling is already running you get a calm
  "No need to run it again — already running from …" instead of a
  second copy.
- **Media tab icon** — the first run registers Elf Bucket's own icon
  in the PS5 Media tab. Clicking the icon opens the UI. Starting Elf
  Bucket from Payload Manager only starts it running with a
  notification; it does not throw a browser at you.
- **Single instance** — clicking Elf Bucket again while it is running
  just shows an "already running" notification. Processes never stack
  up, and it shows as `elf-bucket` in process lists, not the generic
  `payload.elf`.
- **QR phone pairing** — scan the QR code on the TV and Elf Bucket
  opens on your phone, already paired. No token typing.
- **Made for the TV** — English, soft grey PS1 theme, side panel,
  large text, controller/D-pad friendly.

> **Good to know:** we don't show core ELFs, so you don't double-run
> them and kernel panic. The jailbreak foundation stays out of the
> bucket and can never be started or stopped from Elf Bucket.

No upload feature, no autostart. LAN only — never port-forward it.

## Install

Elf Bucket installs through Payload Manager's custom sources, so
updates arrive the same way as every other payload:

1. Open the Payload Manager dashboard.
2. Go to **Settings → Manage Sources → Add Source**.
3. Paste this source URL and choose **Add**:

   ```text
   https://raw.githubusercontent.com/baliboyish/Elf-Bucket/main/payloads.json
   ```

4. Install **Elf Bucket** from the catalog.
5. Launch it once from Payload Manager. It starts running, registers
   its Media tab icon, and shows a notification.
6. From then on, open the UI any time from the **Media tab icon**,
   and scan the QR code there if you want it on your phone.

Prefer doing it by hand? Download `elf-bucket-vX.Y.Z.elf` from the
[latest release](https://github.com/baliboyish/Elf-Bucket/releases/latest)
and add it as a local payload in Payload Manager. The custom source
above is the easier path, because of updates:

## Update

When a new Elf Bucket release is published, the source catalog points
at it automatically. Refresh Payload Manager, and Elf Bucket shows an
update like any other payload — install it and the old copy is
replaced in place. No manual JSON editing, no deleting the old entry
first, no duplicate Elf Buckets.

One thing to know: if you also keep a hand-copied local Elf Bucket,
Payload Manager treats that as a separate entry from the source one.
Pick one home for it — the source install is the one that updates
itself.

## How it works, in plain words

Think of Elf Bucket as a bucket with a notebook:

1. **It looks in the drawers.** Each time it starts, it scans the
   Payload Manager folder, the HEN Toolbox folder, and USB payload
   folders, and writes down every ELF it finds.
2. **It recognises families.** Copies of the same payload are grouped
   as siblings on one card. A fingerprint check (SHA-256) confirms
   known payloads exactly; when a payload is not in the notebook yet,
   Elf Bucket reads the name and version written inside the file and
   labels that as a guess.
3. **It checks who is actually running.** The console's own process
   list decides the green `RUNNING` badges. Anything it cannot
   confirm is shown as `NOT DETECTED` — never dressed up as fact.
4. **It starts and stops carefully.** Starting sends the copy you
   picked to the ELF loader, after checking no sibling is already
   running. Stopping only applies to daemon payloads it can attribute
   to a process.
5. **It keeps the foundation out of reach.** Core ELFs are not shown
   and cannot be started or stopped from Elf Bucket, so an accidental
   double-run cannot kernel panic your console.
6. **It serves one small page.** The UI is a local web page on the
   console itself, opened from the Media tab icon on the TV or by QR
   code on your phone. Nothing leaves your home network.

## Troubleshooting

- **"Unsupported repository" when adding the source** — the source
  URL must be the `payloads.json` link above, pasted exactly. If it
  still complains after an update, clear the catalog cache
  (Settings → Repository Cache → Clear Cache) and refresh; installed
  payloads and sources are kept.
- **No Media tab icon yet** — launch Elf Bucket once from Payload
  Manager and watch for the tile-registered notification, then check
  the Media tab. The icon only opens the UI; Elf Bucket itself is
  started from Payload Manager after each jailbreak.
- **Clicking Elf Bucket again does nothing new** — that is the
  single-instance guard: it is already running, and the notification
  says so. Open the UI from the Media tab icon.
- **A payload shows `NOT DETECTED` but you started it elsewhere** —
  Elf Bucket only claims what it can see in the process list. Start
  it from Elf Bucket and the status, source, and PID are tracked
  exactly.

## Build

Requires the [ps5-payload-dev SDK](https://github.com/ps5-payload-dev/sdk)
and clang/LLD 18.

```sh
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
export LLVM_CONFIG=/usr/bin/llvm-config-18
make            # -> elf-bucket.elf
clang -Wall -Werror -O2 -o /tmp/test_core tests/test_core.c && /tmp/test_core
```

Never add `-lSceAppInstUtil` to the main Makefile (it kills the payload
before `main()` on FW 14.00); tile registration loads it dynamically.
`make AUTO_BROWSER=1` restores the legacy auto-open-browser build.

## Layout

- `src/main.c` — scanner, procwatch, tiny HTTP server, QR pairing
- `src/core.h` — identity DB, strings probe, sibling grouping,
  start/stop decisions (host-testable)
- `src/tile.h` — Media tile registration (dynamic, self-healing)
- `src/qrcodegen.c/.h` — QR code generation (Nayuki, MIT)
- `src/sha256.h` — self-contained SHA-256
- `assets/ui.html` — soft grey PS1 UI, embedded at build time
- `payloads.json` — Payload Manager custom-source catalog, kept in
  sync with releases automatically
- `tests/test_core.c` — host-side unit tests
- `VERSIONS.md` / `CHANGELOG.md` — release history with SHA-256 hashes
- `PLAN.md` — development plan and locked product decisions

## License

GPLv3+ (linked against ps5-payload-sdk). See [LICENSE](LICENSE).
