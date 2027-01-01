# Changelog — Elf Bucket Fixes (PS5 Fat FW 14.00)

## 1. Single-Instance Guard (`src/main.c`)
- Added `#include <fcntl.h>` and `#include <sys/file.h>`.
- Added lightweight `GET /api/health` endpoint returning `{"app":"Elf Bucket","ok":true}` without running `take_snapshot()`.
- Updated `probe_running_bucket()` to query `GET /api/health` and loop `read()` until EOF or buffer full (fixes split header/body reads and `/api/state` scan timeouts).
- Added atomic `flock()` lockfile guard (`/data/elf-bucket.lock`, `LOCK_EX | LOCK_NB`) immediately after `kernel_set_proc_rootdir()`, keeping `lock_fd` open for the process lifetime. On `EWOULDBLOCK`/`EAGAIN`, opens/refocuses `http://127.0.0.1:8717/` (when `EB_AUTO_BROWSER=1`), notifies if needed, closes `lock_fd`, and calls `_exit(0)`. Kernel releases `flock()` automatically on crash, `SIGKILL`, or reboot.
- On `EADDRINUSE` fallback when `probe_running_bucket()` succeeds, closes `srv`, launches TV browser, notifies if needed, closes `lock_fd`, and calls `_exit(0)`. On socket/bind/listen failure, closes descriptors and calls `_exit(1)`.
- All existing project constraints preserved (`src/core.h`, `assets/ui.html`, port `8717`, `elfldr` `9021`, `kstuff`/`AniketosHEN` locking, hidden core ELFs, honest `NOT DETECTED`, no upload/autostart/GTA, English soft grey PS1 UI).

## 2. Media Tile Metadata & Icon
- `package/media-tile/ELFB00001/sce_sys/param.json`: added missing required Media tab fields (`contentBadgeType: 2`, `contentId`, `conceptId`, `contentVersion`, `masterVersion`) while preserving `applicationCategoryType: 65536`, `titleId: "ELFB00001"`, `deeplinkUri: "http://127.0.0.1:8717/"`, and `localizedParameters`.
- `package/media-tile/ELFB00001/sce_sys/icon0.png`: converted from `256x256` 8-bit RGB (`color_type=2`) to `512x512` 32-bit RGBA PNG (`color_type=6`).

## 3. FW 14.00 Safe Tile Diagnostic (`src/tile_diag.c`)
- Replaced full-path `sceKernelLoadStartModule("/system/common/lib/libSceAppInstUtil.sprx")` (which hangs in `STOP` on FW 14.00) with a read-only `kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle)` check first.
- Fixed `sceAppInstUtilAppInstallAll` signature to `int (*)(void *)` and passed `NULL`.
- Added `statlog` checks for `/system_ex/app/ELFB00001/sce_sys/param.json` and `/system_ex/app/ELFB00001/sce_sys/icon0.png`.
- Added `close_log()` helper to cleanly `fclose(g_log)` on every exit path.
- Kept separate from `elf-bucket.elf`; did NOT add static `-lSceAppInstUtil` to `Makefile` (kills installer before `main()` on FW 14.00).

## Build Note
- `PS5_PAYLOAD_SDK` / `clang-18` is not installed in this VM, so `.elf` binaries must be rebuilt on a machine with `ps5-payload-dev` SDK installed (`make`).
- Host-side `tests/test_core.c` compiled and passed, `param.json` validated as JSON, and `icon0.png` verified as `512x512` RGBA PNG.
