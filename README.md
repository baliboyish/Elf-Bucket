# Elf Bucket

*Every ELF on your PS5, one bucket.*

Having Payload Manager and the HEN Toolbox as separate, independent ELF
sandboxes is frustrating. Elf Bucket is a unified ELF-gathering brew that
collects every ELF on your PS5 into one bucket: auto-detected from Payload
Manager, AniketosHEN Toolbox and HDD, duplicates grouped as siblings,
running state shown honestly, identification badges that never dress a
guess up as a fact.

## What it does

- **Auto-detect** ELFs from Payload Manager (`/data/pldmgr/payloads`),
  AniketosHEN Toolbox (`/data/AniketosHEN_2.0/payloads`) and HDD payload
  folders, grouped as sibling families when copies exist in more than one
  place.
- **Honest status**: not detected running means `NOT DETECTED`. Elf Bucket
  never invents a running state.
- **Start/stop daemons** with anti-double protection ("No need to run it
  again — already running from …"). Start sends a copy to elfldr port
  9021; stop SIGKILLs an attributed daemon pid.
- **Core ELFs are hidden** (kstuff, AniketosHEN, bootstrapper, elfldr)
  — so your system does not kernel panic. They are never started or
  stopped from Elf Bucket.
- **Single instance**: clicking Elf Bucket again while it is running
  only shows a calm "already running" notification instead of
  stacking processes.
- **Media tile icon**: first run registers its own ELFB00001 tile;
  clicking the icon in the Media tab opens the UI. Starting Elf
  Bucket from Payload Manager just starts it running with a
  notification — it does not auto-open the browser.
- **Named process**: shows as `elf-bucket` in process lists, not
  the generic `payload.elf`.
- **QR phone pairing**: scan the QR code on the TV to open Elf Bucket on
  your phone, already authenticated. No token typing.
- **TV web UI**: English, soft grey PS1 theme, side panel, large text,
  controller/D-pad friendly, opened from the Media tab icon
  (`http://127.0.0.1:8717/`).

No upload feature, no autostart. LAN only — never port-forward it.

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

## Install

Add the Payload Manager custom source
`https://raw.githubusercontent.com/baliboyish/Elf-Bucket/main/payloads.json`
(Settings → Manage Sources → Add Source) and install Elf Bucket, or
copy `elf-bucket.elf` into Payload Manager's local payloads
(`/data/pldmgr/payloads/local/elf-bucket/`, see `package/pldmgr-local/`).
Launch it once from Payload Manager: it starts running, registers its
Media tile icon, and notifies you. Then open the UI any time from the
Media tab icon, and scan the QR code there to use it from your phone.

## Layout

- `src/main.c` — scanner, procwatch, tiny HTTP server, `/api/state`,
  `/api/health`, `POST /api/start`, `POST /api/stop`, QR pairing
- `src/core.h` — identity DB, strings probe, sibling grouping,
  start/stop decisions (host-testable)
- `src/qrcodegen.c/.h` — QR code generation (Nayuki, MIT)
- `src/sha256.h` — self-contained SHA-256
- `assets/ui.html` — soft grey PS1 UI, embedded at build time
- `tests/test_core.c` — host-side unit tests
- `VERSIONS.md` / `CHANGELOG.md` — release history with SHA-256 hashes
- `PLAN.md` — development plan and locked product decisions

## License

GPLv3+ (linked against ps5-payload-sdk).
