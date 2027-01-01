# Elf Bucket — Development Plan

> **Elf Bucket** *(in development)* — hope the name isn't taken.
> Having Payload Manager and the HEN Toolbox as separate, independent ELF
> sandboxes is frustrating. So: a unified ELF-gathering brew that collects
> every ELF loaded on your PS5 into one bucket.
> Tagline: *Every ELF on your PS5, one bucket.*

Status: **phase 2 built 2026-12-31; auto-browser disabled 31 Dec
(Media tile is the door, Payload Manager start = server + notification)** (elf-bucket.elf
164,712 B, SHA-256
b065d92762f24ca206c250cd90a39346c6b63390ec75407d4ebbc97bb2be9682;
on/off daemon proven live on console that day; TV door host-tested,
NOT yet injected — console test only with user present + gas; see
~/workspace/proactivity/elf-bucket-phase2-31-des-2026.md). Phase 1
read-only proved itself live on the user's FW 14.00 PS5 that day
(14 groups / 18 copies, grouping fixed after live false-positives;
see elf-bucket-phase1-skeleton-31-des-2026.md). Written 2026-12-31 ~02:30 WIB in the VM while the user sleeps, per
user authorization ("boleh silakan... tes-tes dulu aja nanti di PS5 besok").
First console test happens **with the user present**. No PS5 contact at night.

Reference material:
- Mockup (user redesign, polished): `~/workspace/your_files/elf-bucket/Elf-Bucket-Mockup.html`
- Earlier Space mockup: artifact `mockup-brew-elf-ps5`
- Hash manifest: `~/workspace/proactivity/manifest-payload-ps5-29-des-2026.md`
- Payload architecture notes: `~/workspace/proactivity/arsitektur-payload-ps5-30-des-2026.md`

---

## 1. Product decisions (locked by user, 2026-12-31 night)

- **Management only.** No upload, no autostart (Payload Manager's job),
  no GTA start sequence. Focus: the ELFs themselves.
- **Local web server ELF.** Small ELF on the PS5 serves the UI over HTTP;
  user opens it from phone/PS5 browser. Same pattern as ShadowMountPlus
  web UI (:10101) and Payload Manager web UI.
- **Auto-detect, general.** Scan known source folders; group duplicates as
  siblings in one family. User's setup is the first test case, not a
  hard-coded sandbox.
- **Anti-double-running, informative tone.** Clicking a sibling while
  another copy runs shows a calm blue message:
  *"No need to run it again — already running from Payload Manager."*
  Never red, never error-like.
- **Running tab.** What is running now, and from which source.
- **Identification badges, honest about certainty:**
  `SHA-256 verified` / `Detected from binary strings (guess)` /
  `Version unknown`. A guess must never look like a fact.
- **kstuff locked.** No stop button for kernel-attached payloads.
- **UI:** English. Soft grey PS1 theme. Colour rules only carry status:
  green = running/on, calm blue = informative, red = needs attention only,
  pink = Elf Bucket accent. Source badges neutral grey.
- **Phase 1 is read-only.** List + running status, zero mutation.

## 2. Toolchain research (realistic path)

### Primary: ps5-payload-dev/sdk (ps5-payload-sdk)
- Repo: https://github.com/ps5-payload-dev/sdk
  (moved from john-tornblom/ps5-payload-sdk; some artifacts originate from
  PS5Dev/PS5SDK https://github.com/ps5dev/ps5sdk)
- Dynamic-linking SDK for payloads on exploited PS5s. Known-working ELF
  loaders include ps5-payload-elfldr (our port 9021 path), websrv,
  bdj-ipv6-hen, jar-loader, remote lua loader.
- **License:** GPLv3+ for most files; `include/freebsd` under BSD licenses.
  Implication: if Elf Bucket is ever distributed, plan on GPLv3+ for the
  ELF (linking the SDK), keep the web UI assets clearly licensed too.
  Decide before any public release; private use is unaffected.
- **Prerequisites (Debian):** `bash clang-18 lld-18 wget` required;
  `socat cmake meson pkg-config python3 python3-pyelftools` optional.
  Fedora/macOS variants in README. **Clang/LLD 18 is pinned** — field
  reports (GBAtemp 14.40 guide, Dec 2026) warn clang 19 startup/linker
  material gets rejected at process creation; verify the `.comment`
  section of built ELFs shows 18.x.
- **Install:** binary release zip
  (`releases/latest/download/ps5-payload-sdk.zip`) extracted to e.g.
  `/opt/ps5-payload-sdk`, or build from source
  (`make DESTDIR=/opt/ps5-payload-sdk install`, optional `libcxx.sh`).
- **Build a payload:** `export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk`,
  `make -C samples/hello_world`; sample `test` target sends to
  `PS5_HOST:PS5_PORT` (9021) — we will NOT use `test` unattended; sending
  to the console only with user present and explicit gas.
- Toolchain wrappers: `prospero-clang`, `prospero-pkg-config`,
  `toolchain/prospero.mk`. Optional libs via pkg-config include
  libmicrohttpd (seen in Elf Arsenal's Makefile) — but see §3, we likely
  don't need it.

### VM reality check (checked 2026-12-31)
- VM has clang **23.1.8**, lld, make, cmake, python3. **No clang-18**,
  no `/opt/ps5-payload-sdk`. So before first compile: install clang-18/
  lld-18 side-by-side (apt.llvm.org llvm.sh 18) or build inside a
  container/venv-like prefix so the VM's default clang 23 is untouched.
  Do not build payloads with clang 23 and hope.
- Kilo CLI 7.10.0 present and usable with free models (used tonight,
  read-only second opinion, §8). OpenCode CLI free models hung before —
  not forced.

### Proof the shape works (prior art, same SDK)
- **ps5-exporter** (Marice): read-only payload, own small HTTP/1.0 server
  on BSD sockets, *no libraries beyond the SDK*, serves `/metrics` :9100,
  loaded via Payload Manager or `nc <ps5> 9021`. This is almost exactly
  Elf Bucket phase 1's shape. https://github.com/Marice/ps5-exporter
- **ShadowMountPlus**: daemon + web UI :10101, no auth, LAN only — our
  security cautionary tale (§7).
- **Sonic Loader / Elf Arsenal**: big all-in-one websrv payloads on the
  same SDK (libmicrohttpd etc.). We deliberately stay much smaller.
- **ftpsrv (drakmor)**: daemon + virtual `/proc` (`/proc/_all_` process
  table, DELE pid = SIGKILL) — proves process listing/kill is feasible
  from payload context; we implement our own, not depend on ftpsrv.

## 3. Architecture

```
elf-bucket.elf  (C, ps5-payload-sdk, single file-ish, -Os)
├── scanner      walk source folders, stat + hash + strings probe
├── registry     in-memory groups/siblings (rebuilt each scan, cached)
├── procwatch    process table snapshot -> running state, pid, since
├── actions      start (send file bytes to elfldr 127.0.0.1:9021),
│                stop (SIGKILL daemon pid) — phase 2+, gated
└── httpd        tiny HTTP/1.0 on BSD sockets, embedded UI (one HTML)
                 GET /            UI (mockup, adapted)
                 GET /api/state   JSON: groups, siblings, running, log
                 POST /api/start  {copy_id}   (phase 2)
                 POST /api/stop   {copy_id}   (phase 2, daemons only)
```

- **No external libs beyond SDK** (ps5-exporter precedent). SHA-256:
  small public-domain implementation vendored with license noted, or SDK
  crypto if available — verify at build time.
- **Port:** pick something unused in user's setup. Taken: 9021 elfldr,
  9020 AniketosHEN loader, 2121 FTP, 8080 AniketosHEN web, 8082 Garlic
  SaveMgr, 10101 ShadowMount, 3232 klog, 9090 package queue, 53 DNS.
  Candidate: **8717** ("ELF" on a keypad-ish, memorable) — confirm free
  on console before locking. Bind 0.0.0.0 LAN like peers, with §7 rules.
- **UI embedded** as a compressed string asset generated from the mockup
  HTML at build time, so mockup and product UI can't drift silently.
- **State is derived, not stored** (phase 1): every `/api/state` rescans
  or uses a short-TTL cache. Only persistent file Elf Bucket ever writes
  (later phases): its own config/identity DB under `/data/elf-bucket/`,
  never inside Payload Manager/AniketosHEN folders.

### Source folders (auto-detect)
| Source | Path | Notes |
|---|---|---|
| Payload Manager | `/data/pldmgr/payloads/{local,repo}/<slug>/*.elf` + sibling `meta.json` | meta.json = origin/version hint; entry can be a ghost if .elf missing — show as needs-attention, don't hide |
| AniketosHEN | `/data/AniketosHEN_2.0/payloads/*.elf` | flat; autostart markers exist but are Payload Manager/HEN business — read-only display at most, never edit |
| HDD | `/mnt/usb0/Payloads/*.elf` (and usb1..7 if present) | backups live here, e.g. orbit_store 29MB backup |
| Manual / inject | — | ELFs sent straight to elfldr (e.g. OpenLeonidaMenu) have no file on console; they can only appear via process table as "running, no file known" |

Explicitly **not** scanned: `/data/AniketosHEN_2.0/assets/` (internal
components, e.g. small ftpsrv 192,728 B), `update/` staging, plugins,
cheats. Elf Bucket manages payload ELFs, not HEN internals.

## 4. Identification — 3 layers (Gemini suggestion, adopted)

Never trust the filename; ELFs get renamed.

1. **SHA-256 fingerprint (fact).** Hash every candidate file; match
   against a local identity DB seeded from our manifest (kstuff P2K
   `1d159290…`, ShadowMountPlus `ae28a254…`, ftpsrv `284783db…`,
   ViceTuner `ec3637ce…`, orbit-store `37fd4bb5…`, Leonida `71c1aca9…`,
   bootstrapper, PS5Upload, old kstuff backup…). Match →
   `SHA-256 verified`, name+version certain.
   - Cost concern: orbit-store is 60 MB, bootstrapper 43 MB. Hashing is
     read-only but not free; cache by (path, size, mtime) and hash lazily
     in background, UI shows "identifying…" meanwhile. Never block scan.
2. **Strings probe (guess).** Scan printable strings for known banner
   patterns (`1.16.2-ng`, `kstuff`, `p2k`, `nanoDNS`, version regexes).
   Result → `Detected from binary strings (guess)`, dashed badge.
   Cap the scan (first N MB / string count) so a 60 MB file stays cheap.
3. **GitHub release metadata (verification, optional/later).** For known
   repos, release asset digests (`repo.json` / releases API) can promote
   a guess to verified. Network from console is a phase-3 luxury; the
   identity DB can also be updated from the VM side. Never required for
   core function; console may be offline by design (DNS blocking).

Fallback: `Version unknown` (red, needs attention) — user can tag
manually later; until then Elf Bucket still knows two files differ by
hash, it just won't invent a label. Obfuscated payloads land here.

## 5. Data model — sibling groups

```jsonc
Group {
  id,                 // stable slug from identity, not filename
  name,               // "ftpsrv"
  description,
  kind: "family" | "solo",
  running_copy_id,    // null | copy currently running
  version_spread,     // true if siblings differ in version -> calm blue note
  copies: [Copy]
}
Copy {
  id,                 // hash of (source, path)
  source: "payload-manager" | "aniketoshen" | "hdd" | "inject",
  path, filename, size, mtime,
  sha256,             // full, UI shows prefix
  identity: { name, version, badge: "verified"|"strings-guess"|"unknown" },
  state: "off" | "running" | "starting" | "stopping" | "unknown",
  pid, running_since, // when running
  stoppable: bool,    // daemon with own process
  locked: bool,       // kstuff / kernel-attached: no stop, ever
  started_by: "elf-bucket" | "external" | "unknown"
}
```

Grouping rules, in order:
1. Same SHA-256 → same family, identical siblings (user's hybrid copies).
2. Same verified identity name, different hash → same family, version
   spread note (e.g. ftpsrv old vs new, orbit-store 60MB vs 29MB backup).
3. Same strings-guess name → same family, marked as guessed grouping.
4. Otherwise solo. Unknowns stay solo until tagged — never merge on
   filename alone.

Running-state honesty (from architecture discussion):
- Elf Bucket records what **it** started (copy_id → pid, time). Those
  are certain.
- Processes started externally (Toolbox click, Payload Manager) are
  matched by process name only → `running, source not certain`. UI says
  so; it never fabricates a source.
- Injected in-game menus (Leonida) attach to the game process; they may
  be invisible in the process table. Absence ≠ proof of not running.

## 6. On/off boundaries (honest limits)

- **On:** send the copy's file bytes to elfldr `127.0.0.1:9021`
  (same as tonight's Leonida inject, from inside). Before sending:
  anti-double check against group running state → informative message,
  no send. Respect kstuff timing: never start anything in the first
  seconds while kstuff is patching; if kstuff state is unknown, warn.
- **Off:** only daemons with their own process (ftpsrv, ShadowMountPlus,
  orbit-store, nanoDNS…). SIGKILL by pid, then verify process gone.
  ShadowMount stop warning: user rule — stop before BF Pilot
  copy/backup (kernel panic history); UI repeats that caution.
- **Never off:** kstuff (kernel patches, unload = restart), ViceTuner /
  Leonida-style in-game attach, AniketosHEN core. Locked UI, explanation
  text, no fake buttons.
- **Never start twice:** double kstuff = KP/hang. kstuff group gets the
  strictest anti-double: any kstuff sibling running/unknown → no start,
  informative message, suggest restart if they truly need the other.

## 7. Security posture

- LAN-only by design, like every peer payload; **never** port-forward.
  UI banner says so. (ShadowMount :10101 no-auth is the cautionary tale;
  we at least keep phase 1 read-only so exposure = information only.)
- Phase 2+ actions (start/stop) raise the stakes: consider a simple
  token shown on console notification / stored in `/data/elf-bucket/`,
  required for POSTs. Decide with user before phase 2 ships.
- Parser hardening: malformed/truncated/zero-byte ELFs, huge filenames,
  deep nesting, weird characters must not crash the scanner
  (Kilo second opinion, §8). All file reads bounded; no writes in phase 1.
- No telemetry, no phone-home. GitHub metadata check (phase 3) is
  opt-in and read-only.

## 8. Second opinion (Kilo CLI, free model, read-only)

Asked `kilo/kilo-auto/free` for architectural risks + first tests.
Useful points folded into this plan: corrupt-ELF resilience, badge
spoofing test (flip one byte → must drop from verified), state drift /
rapid toggle races, folder mutation during scan, phase-1 boundary proof
(timestamps/contents unchanged), network exposure check from a second
device, reboot repeatability. No paid models, no credits used.
OpenCode CLI not used (free models hung previously).

## 9. Phased development

### Phase 0 — toolchain proof (VM only, no console)
- Install clang-18/lld-18 side-by-side + ps5-payload-sdk release zip
  under `~/workspace/elf-bucket/toolchain/` (keep VM clean, no sudo
  into /opt unless user approves).
- Build SDK `samples/hello_world`; verify ELF `.comment` shows clang
  18.x; record exact SDK version/commit in repo.
- Skeleton repo: `src/main.c`, `src/scan.c`, `src/identify.c`,
  `src/httpd.c`, `assets/ui.html` (from mockup), Makefile via
  `prospero.mk`. Host-side unit tests for grouping/identity logic with
  fixture files (manifest hashes as fixtures) — logic must be testable
  without a console.

### Phase 1 — read-only bucket (first console test, user present)
- Scanner + identity layers 1–2 + process snapshot + `/api/state` +
  embedded UI (groups, Running tab, badges, colour rules).
- **No start/stop endpoints at all** (not just hidden buttons).
- Success criteria on user's PS5 (FW 14.00): UI loads from phone;
  ShadowMountPlus/ftpsrv/ViceTuner show as families with identical
  siblings; kstuff P2K solo + locked; orbit-store solo; running states
  match reality (check against ftpsrv `/proc/_all_`); file timestamps
  unchanged after use; corrupt-ELF fixture doesn't crash it.
- Delivery for test: send ELF to elfldr 9021 once, with user watching,
  after normal JB sequence. Elf Bucket does not autostart, does not
  install itself anywhere in phase 1.

### Phase 2 — on/off for daemons (built 2026-12-31, VM only)
- `POST /api/start {copy_id}`: fresh server-side snapshot + decision
  before any send. Sibling already running → HTTP 200 calm message
  "No need to run it again — already running from <source>." (source
  named only when Elf Bucket itself started it; otherwise honest
  "which sibling copy it came from is not certain"). Just-started
  pending window (60 s, pid not seen yet) blocks rapid re-clicks.
  Otherwise ELF-magic check, then copy bytes → elfldr 127.0.0.1:9021,
  started-by + time recorded, brief pid poll for an honest reply.
- `POST /api/stop {group|copy_id}`: daemon groups only (ftpsrv,
  ShadowMountPlus, orbit-store, PS5Upload, pldmgr, bfpilot, nanoDNS)
  with an attributed pid; SIGKILL + verify gone (proc table / ESRCH /
  zombie-aware). Locked (kstuff, ViceTuner, AniketosHEN,
  OpenLeonidaMenu, bootstrapper) refused informatively, no stop
  button in UI — and no Start either (safety fix 31 Dec: server
  refuses to send locked/one-shot payloads at all; AniketosHEN
  merges with its pldmgr/Toolbox copy so it shows RUNNING with
  that pid instead of a dangerous OFF).
  Cautions in UI: ShadowMount before BF Pilot, PS5Upload = Tailscale
  path, ftpsrv = FTP access.
- Token decision (§7): 6-digit token generated per boot
  (arc4random), shown only in the startup TV notification, required
  as `X-Bucket-Token` for POSTs; UI saves it in browser localStorage.
  8 wrong tries → POST lockout 60 s. GET stays open on LAN.
- UI: Start per copy (two-click confirm; already-running click goes
  straight to the calm message), Stop per running daemon group,
  toast (blue info / green done / red attention), activity log card,
  token box in side panel. Side-panel TV layout unchanged.
- Still no upload/autostart/GTA, still zero filesystem writes
  (token/log/started-by are memory-only; reboot = clean rollback).
- Host-verified: unit tests (anti-double, pending, locked, token,
  JSON/header parse, copy id) + stub-kernel functional test (401
  without/wrong token, already-running sends nothing, stop kills pid,
  start delivers ELF bytes to fake elfldr, pending blocks resend,
  activity log). Console test matrix next, with user: kill phase-1
  instance (pid 193) or reboot, inject phase 2, read token off TV,
  start ShadowMountPlus sibling → click other sibling → calm message;
  stop it → Running clears; kstuff Start while running → calm
  refusal; rapid toggles.

### TV browser door (built 2026-12-31, VM only)
- User: click the Elf Bucket icon, browser opens on TV like Payload
  Manager/ViceTuner (127.0.0.1), no native homebrew, no QR scan.
- Mechanism (public source): pldmgr calls
  `sceSystemServiceLaunchWebBrowser("http://127.0.0.1:<port>")` after
  its daemon is up; SDK `samples/browser` shows UserService init first.
  ViceTuner instead registers a Media tile (`VTUN00001`, param.json
  `deeplinkUri` loopback + icon, AppInstUtil) — filesystem-writing,
  deferred pending its own user decision.
- Elf Bucket now launches the TV browser at `http://127.0.0.1:8717/`
  after listen; a second icon click while running probes the live
  instance and just re-opens the browser. Loopback POSTs waive the
  token with CSRF guards (custom header + exact Host/Origin); LAN
  POSTs still need the token. UI on 127.0.0.1 hides the token box.
- Payload Manager local slot package prepared (not uploaded):
  `package/pldmgr-local/elf-bucket/` → copy to
  `/data/pldmgr/payloads/local/elf-bucket/` only on user gas.

### Phase 3 — polish / general release prep
- Identity DB update path (GitHub metadata, opt-in), manual tagging for
  unknowns, HDD usb1..7, ghost-entry handling polish, README with the
  polished pitch, license decision (GPLv3+ if distributed), name check
  ("hope the name isn't taken" — search GitHub/homebrew scene first).

## 10. Tomorrow's test session (with user, ~30 min)

1. User runs normal JB sequence; confirms PS5Upload/ftpsrv state.
2. Wi sends phase-0/1 ELF to elfldr 9021 **only on user's gas**.
3. Open `http://<ps5-ip>:<port>/` on phone; compare groups vs manifest.
4. Cross-check Running tab vs ftpsrv `/proc/_all_` banner/pids.
5. Badge check: known files verified; (optional) renamed copy still
   verified by hash — filename independence proof.
6. Leave it running during GTA session? Observe only; no toggles exist
   in phase 1. Note CPU/RAM feel, any instability.
7. Reboot repeatability once, if user is up for it.

Rollback is trivial: phase 1 writes nothing; reboot removes it.

## 11. Open questions for user

- Port choice (8717?) and whether UI should also be reachable via
  Tailscale/PS5Upload path for Wi to help debug (convenience vs exposure).
- ~~Token for phase-2 actions, or LAN-trust like peers?~~ Decided
  2026-12-31: 6-digit per-boot token from the TV notification.
- Name check + eventual public release, or private tool for his setup
  first? (Affects license/identity-DB scope.)
- AniketosHEN full hash still prefix-only in manifest (`109dcf09…`) —
  phase 1 scanner will compute it live; update manifest from that.
