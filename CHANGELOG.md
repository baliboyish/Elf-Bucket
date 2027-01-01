# Elf Bucket — Changelog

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
