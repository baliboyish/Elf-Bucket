# Elf Bucket — Changelog

## v0.4.5 Tile-thread fix (2027-01-01)

- Fixes fresh-install Media tile registration hanging in
  v0.4.4: disabling auto-browser had also dropped the
  System/User Service link and initialization that tile
  registration needs. Both are restored; UserService is
  initialized in the tile thread before registration.
- No-auto-browser behaviour kept: starting from Payload
  Manager only starts the server + notification; the Media
  tile icon opens the UI. Process name `elf-bucket` kept.
- Dynamic tile registration, manual Start/Stop for non-core
  payloads, and hidden/locked core ELFs are unchanged.
- Compile clean `-Wall -Werror`, unit tests ALL PASS.
  257,792 bytes, SHA-256 `6d51b1c89efe15d0bb16a1acf38094d5a967bbb12747c08f30db0c45b0e4e246`.

## v0.4.4 No auto-browser + process name (2027-01-01)

- Starting Elf Bucket from Payload Manager no longer auto-opens
  the TV browser: it just starts running and shows a
  notification. The Media tile icon is the door that opens the
  UI (tile registration proven on console in v0.4.3).
- Clicking Elf Bucket again while it is already running only
  shows a calm "already running" notification — no browser
  opens, no second instance stacks.
- The process now names itself `elf-bucket` in process lists
  instead of the generic `payload.elf`.
- Dynamic tile registration, manual Start/Stop for non-core
  payloads, and hidden/locked core ELFs are unchanged.
- Compile clean `-Wall -Werror`, unit tests ALL PASS.
  257,744 bytes, SHA-256 `eb9149e5582dc5e7f0af040d3eedd0b3994e54ad5ba152c6a26917504da94f7a`.

## v0.4.3 Dynamic tile registration (2027-01-01)

- Removed static `-lSceAppInstUtil` from main: the v0.4.2 build
  STOPped before its server started on FW 14.00 (clean console
  test). No DT_NEEDED on libSceAppInstUtil.sprx anymore.
- Tile registration is fully dynamic in a detached thread after
  listen: credentials raised/restored around loading the sprx and
  resolving Initialize/Terminate/TitleDir/InstallAll by NID;
  failure is logged and never takes the bucket down.
- Non-core payloads stay unlocked (manual Start/Stop); only core
  ELFs stay hidden/locked.
- Compile clean `-Wall -Werror`, unit tests ALL PASS.
  249,832 bytes, SHA-256
  `e20da605186c75a0b909ed585c40ece0459cd3d66042fee75009ca435078c35d`.

## v0.4.2 Merged tile (2027-01-01, not yet console-tested)
- One ELF only (user): Agy's tile installer merged into main
  (`src/tile.h`). First run writes param.json + pink bucket icon0.png
  (embedded, design shown to user 31 Dec) to
  `/user/app/ELFB00001/sce_sys/` and registers ELFB00001 in a detached
  thread after the server is listening, so tile failure/hang never
  takes the bucket down. Marker `/data/elf-bucket-tile.done` makes it
  once-only; log `/data/elf-bucket-tile-install.log`. Static imports
  only Initialize/Terminate/AppInstallAll; TitleDir dynamic
  (NID Wudg3Xe3heE), fallback AppInstallAll. No separate installer ELF.
- Non-core payloads unlocked: manual Start/Stop; only core ELFs stay locked/hidden.
- Build: 249,936 bytes, SHA-256
  `1bd17034752a30cffcffbdd883bedbf7432bea4c870fc6c7fe49a5e6c1808f3c`.
  Unit tests pass incl. locked-is-core-only.
- Not deployed to PS5; console test with user: tile registers, icon
  in Media tab, click opens 127.0.0.1:8717.

## Publication (2027-01-01)
- Repo published: https://github.com/baliboyish/Elf-Bucket (source v0.4.1
  on `main`, README with tagline and preview `docs/preview.png`).
- GitHub release **v0.4.1** with `elf-bucket-v0.4.1.elf` attached
  (200,184 bytes, SHA-256
  `760f2a4bd6636ccc5a7a35144b7ee6d7575b8689b8951946f519e7f46a179a0c`):
  https://github.com/baliboyish/Elf-Bucket/releases/tag/v0.4.1
- Payload Manager Custom Source added by Gemini: `payloads.json`
  (commit `73f8508`) pointing at the v0.4.1 release; paste
  `https://raw.githubusercontent.com/baliboyish/Elf-Bucket/main/payloads.json`
  in Payload Manager Settings → Manage Sources → Add Source. Future
  releases update `version`/`filename`/`url`/`checksum`/`last_update`.
- Preview image `docs/preview.png` (1600×900, real UI render) added to
  the workspace and the Drive folder.

## v0.4.1 Polish (2027-01-01)
- QR image responsive: `#qr-img` gets `max-width:100%;height:auto` so it does
  not crowd the sidebar padding at 176px width.
- "Good to know" tip now names the hidden core ELFs: "Core ELFs are hidden
  (kstuff, AniketosHEN, bootstrapper, elfldr) — so your system does not
  kernel panic."
- Internal lockout log wording aligned with QR pairing (no more
  "wrong tokens" string).
- v0.4.0 kept in releases/ and Drive as the previous versioned release.

## v0.4.0 QR pairing (2027-01-01)
- QR code on the TV side panel: scan with a phone to open Elf Bucket already
  authenticated, no token typing. Token rides in the QR link once, is stored
  by the phone UI, and the URL is cleaned.
- QR only shown on the TV (loopback); LAN browsers without auth do not get it.
- LAN IP detected from the console, not hardcoded.

## v0.3.0 Compact UI (2027-01-01)
- New compact UI/UX, scrolling main panel, side panel kept, English grey PS1.
- Token box removed from the UI entirely; replaced with the "Good to know"
  tip: "Core ELFs are hidden — so your system does not kernel panic."

## v0.2.0 Single-instance (Gemini patch, 2027-01-01)
- Fixed cumulative instances: clicking Elf Bucket repeatedly in Payload
  Manager stacked processes. Now one instance only; later clicks open the
  browser to the living instance and exit cleanly.
- `GET /api/health` lightweight probe, `probe_running_bucket()` read loop,
  atomic `flock()` on `/data/elf-bucket.lock`, `_exit()` on duplicate/error paths.
- Media tile `param.json` completed (`contentBadgeType`, `contentId`,
  `conceptId`, `contentVersion`, `masterVersion`), icon 512x512 RGBA.
- Safe tile diagnostic: read-only `kernel_dynlib_handle` check, no static
  `-lSceAppInstUtil`, no full-path `sceKernelLoadStartModule` (hangs on FW 14.00).
- Detail: `source/CHANGELOG-FIXES.md`.

## v0.1.0 Core-hide (2026-12-31)
- First live-proven build on PS5 Fat FW 14.00.
- Core ELFs hidden (AniketosHEN, bootstrapper, kstuff, elfldr) with the
  "Good to know" tip; Start of core still refused server-side.
- Honest detection (`NOT DETECTED`), anti-double-running calm message,
  daemon Start/Stop proven (ShadowMountPlus via Payload Manager copy),
  ViceTuner stoppable with honest caution, auto-open browser from
  Payload Manager, self-exclusion.
- Media tile ELFB00001 files installed but registration never succeeded
  (installer died on load; library load hangs) — tile route parked,
  Payload Manager auto-open is the proven door.

## License 2027-01-01
- LICENSE GPLv3 resmi ditambahkan ke root repo baliboyish/Elf-Bucket, commit 7770f9c01540643f8c782df37d1f8eafefb0fea4. Klaim README GPLv3+ sekarang lengkap.
