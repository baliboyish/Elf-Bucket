# Elf Bucket — Versions

| Version | Date | Size (bytes) | SHA-256 | File in releases/ |
|---|---|---:|---|---|
| v0.1.0 core-hide | 2026-12-31 | 165,016 | `71e1182b56a7d0a8d9309805266d6d96365bf3c27ba27beaebe1f4e8ac52d536` | yes |
| v0.2.0 single-instance (Gemini) | 2027-01-01 | 165,288 | `8226f5e2f0ed21fda901a64f19732667adf44f49974144a928e121b69ce41048` | no — overwritten by later builds, hash recorded only |
| v0.3.0 compact UI | 2027-01-01 | 181,672 | `5c0dec730868ac13564a42721f16fadb07ad37e9eee00a9e797e40ddc4dc1d8f` | no — overwritten by later builds, hash recorded only |
| v0.4.0 QR pairing | 2027-01-01 | 200,184 | `99425919fcc8b8e55030587e56c2e0a7bbd3107cd02039ce6a61e61c4de21ba2` | yes |
| v0.4.1 polish | 2027-01-01 | 200,184 | `760f2a4bd6636ccc5a7a35144b7ee6d7575b8689b8951946f519e7f46a179a0c` | yes |
| v0.4.2 merged tile | 2027-01-01 | 249,936 | `1bd17034752a30cffcffbdd883bedbf7432bea4c870fc6c7fe49a5e6c1808f3c` | yes |
| v0.4.3 dynamic tile (no static AppInstUtil) | 2027-01-01 | 249,832 | `e20da605186c75a0b909ed585c40ece0459cd3d66042fee75009ca435078c35d` | yes |
| v0.4.4 no auto-browser + process name | 2027-01-01 | 257,744 | `eb9149e5582dc5e7f0af040d3eedd0b3994e54ad5ba152c6a26917504da94f7a` | yes |
| v0.4.5 tile-thread fix | 2027-01-01 | 257,792 | `6d51b1c89efe15d0bb16a1acf38094d5a967bbb12747c08f30db0c45b0e4e246` | yes |

Latest: **v0.4.5 tile-thread fix** (built, ready to release;
asset attach is manual, filename must end in `.elf`). Fixes
fresh-install tile registration hanging in v0.4.4: System/User
Service stay linked and UserService is initialized before tile
registration, while no-auto-browser behaviour is kept.
Starting from Payload Manager only starts the server +
notification; the Media tile icon opens the UI. The process
names itself `elf-bucket`. Source in `source/` matches v0.4.5. v0.4.3 dynamic tile was
console-proven 2027-01-01 (tile registered, icon in Media tab,
click opens UI); v0.4.2 static-link build STOPped before server
on FW 14.00.
v0.4.2: one ELF only — Media tile installer merged into main; only core ELFs stay locked/hidden.
Old releases are kept, never overwritten or deleted.

Published 2027-01-01: repo https://github.com/baliboyish/Elf-Bucket,
release v0.4.1 at
https://github.com/baliboyish/Elf-Bucket/releases/tag/v0.4.1.
Payload Manager Custom Source:
`https://raw.githubusercontent.com/baliboyish/Elf-Bucket/main/payloads.json`
(`payloads.json` commit `73f8508` points at the v0.4.1 asset + checksum;
update `version`/`filename`/`url`/`checksum`/`last_update` per release).
Preview: `docs/preview.png`.

Note: v0.2.0 and v0.3.0 `.elf` files no longer exist (each build overwrote
the previous deliverable before versioning started). Their hashes above are
the recorded build hashes; the files were not recreated.
