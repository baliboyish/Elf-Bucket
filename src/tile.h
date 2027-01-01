/* Elf Bucket Media tile, merged into the one ELF (user, 1 Jan 2027:
   no separate installer ELF). On first run Elf Bucket writes its own
   tile files (param.json + pink bucket icon0.png, design shown to
   the user 31 Dec) under /user/app/ELFB00001/sce_sys/ and registers
   ELFB00001, so the Media tab icon opens http://127.0.0.1:8717/.
   Registration is FULLY DYNAMIC (v0.4.3): no static import and no
   DT_NEEDED on libSceAppInstUtil.sprx -- v0.4.2 linked it
   statically and the whole ELF STOPped before main/server on
   FW 14.00 (clean console test, 1 Jan 2027). In the detached
   thread, after listen: raise authid to ShellCore + full caps
   (ftpsrv install-ps5 pattern), sceKernelLoadStartModule the
   sprx, resolve Initialize/Terminate/TitleDir/InstallAll by NID,
   register, restore authid/caps. Any failure is logged and the
   bucket stays up.
   Runs in a detached thread AFTER the server is listening: if
   registration hangs or fails, the bucket itself stays up and the
   Payload Manager door keeps working. A marker file makes it
   once-only; deleting the tile files re-arms it. Every step logs
   (fflush+fsync) to /data/elf-bucket-tile-install.log. */
#include "tile_icon.h"

/* Linked (Makefile, v0.4.5): UserService must be present and
   initialized before AppInstUtil registration, exactly as in
   the console-proven v0.4.3 (where auto-browser launch did it).
   v0.4.4 removed both the link and the init together with
   auto-browser and STOPped in LoadStartModule. Initializing
   UserService does not open any browser. */
int sceUserServiceInitialize(void *);

/* Dynamic only: resolved by NID at runtime, never linked. */
int sceKernelLoadStartModule(const char *path, size_t args,
                             const void *argp, unsigned int flags,
                             void *opt, int *res);
/* NIDs: sha1(name+salt), reversed first 8 bytes, base64 ('/'->'-');
   verified: TitleDir -> Wudg3Xe3heE (known). */
#define EB_NID_INIT      "540lotO7oHE"  /* sceAppInstUtilInitialize */
#define EB_NID_TERMINATE "kLLazhNh6d4"  /* sceAppInstUtilTerminate */
#define EB_NID_TITLEDIR  "Wudg3Xe3heE"  /* ..AppInstallTitleDir */
#define EB_NID_INSTALLALL "+scQA5stvjs" /* ..AppInstallAll */

#define EB_TILE_DIR "/user/app/ELFB00001"
#define EB_TILE_SYS EB_TILE_DIR "/sce_sys"
#define EB_TILE_PARAM EB_TILE_SYS "/param.json"
#define EB_TILE_ICON EB_TILE_SYS "/icon0.png"
#define EB_TILE_MARKER "/data/elf-bucket-tile.done"
#define EB_TILE_LOG "/data/elf-bucket-tile-install.log"

static const char EB_TILE_PARAM_JSON[] =
  "{\n"
  "  \"applicationCategoryType\": 65536,\n"
  "  \"contentBadgeType\": 2,\n"
  "  \"titleId\": \"ELFB00001\",\n"
  "  \"contentId\": \"IV0000-ELFB00001_00-ELFBUCKET0000001\",\n"
  "  \"conceptId\": \"10001\",\n"
  "  \"contentVersion\": \"01.000.000\",\n"
  "  \"masterVersion\": \"01.00\",\n"
  "  \"deeplinkUri\": \"http://127.0.0.1:8717/\",\n"
  "  \"localizedParameters\": {\n"
  "    \"defaultLanguage\": \"en-US\",\n"
  "    \"en-US\": { \"titleName\": \"Elf Bucket\" }\n"
  "  }\n"
  "}\n";

static FILE *eb_tile_logf;
static void eb_tile_log(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (eb_tile_logf) {
    vfprintf(eb_tile_logf, fmt, ap);
    fputc('\n', eb_tile_logf);
    fflush(eb_tile_logf);
    fsync(fileno(eb_tile_logf));
  }
  va_end(ap);
}

static int eb_tile_file_ok(const char *path, uint64_t want_size) {
  struct stat st;
  if (stat(path, &st)) return 0;
  return want_size == 0 || (uint64_t)st.st_size == want_size;
}

static int eb_tile_write(const char *path, const void *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) {
    eb_tile_log("write FAIL %s errno=%d (%s)", path, errno,
                strerror(errno));
    return -1;
  }
  size_t w = fwrite(data, 1, len, f);
  fflush(f);
  fsync(fileno(f));
  fclose(f);
  if (w != len) {
    eb_tile_log("write short %s %zu/%zu", path, w, len);
    return -1;
  }
  eb_tile_log("wrote %s (%zu bytes)", path, len);
  return 0;
}

static void *eb_tile_thread(void *arg) {
  (void)arg;
  /* Let the server + TV browser come up first. */
  sleep(2);
  int files_ok = eb_tile_file_ok(EB_TILE_PARAM, 0) &&
                 eb_tile_file_ok(EB_TILE_ICON, EB_TILE_ICON_PNG_LEN);
  if (files_ok && eb_tile_file_ok(EB_TILE_MARKER, 0))
    return NULL; /* already registered once; stay quiet */

  eb_tile_logf = fopen(EB_TILE_LOG, "a");
  eb_tile_log("=== tile install (merged, one ELF) pid=%d ===",
              (int)getpid());

  mkdir(EB_TILE_DIR, 0755);
  mkdir(EB_TILE_SYS, 0755);
  int ok = 0;
  if (!eb_tile_file_ok(EB_TILE_PARAM, 0))
    ok |= eb_tile_write(EB_TILE_PARAM, EB_TILE_PARAM_JSON,
                        strlen(EB_TILE_PARAM_JSON));
  if (!eb_tile_file_ok(EB_TILE_ICON, EB_TILE_ICON_PNG_LEN))
    ok |= eb_tile_write(EB_TILE_ICON, EB_TILE_ICON_PNG,
                        EB_TILE_ICON_PNG_LEN);
  if (ok) {
    eb_tile_log("abort: could not write tile files");
    notify("Elf Bucket tile: could not write tile files - check log");
    if (eb_tile_logf) fclose(eb_tile_logf);
    eb_tile_logf = NULL;
    return NULL;
  }

  /* v0.4.5: initialize UserService first, normal credentials,
     as v0.4.3's browser launch did before registration. */
  int usrc = sceUserServiceInitialize(0);
  eb_tile_log("UserServiceInitialize rc=%d", usrc);

  /* Fully dynamic registration. Raise credentials first
     (ShellCore authid + full caps, ftpsrv pattern), load the
     sprx, resolve by NID. Restore credentials afterwards. */
  uint64_t old_authid = kernel_get_ucred_authid(-1);
  uint8_t old_caps[16];
  kernel_get_ucred_caps(-1, old_caps);
  uint8_t full_caps[16];
  memset(full_caps, 0xff, sizeof full_caps);
  kernel_set_ucred_authid(-1, 0x3800000000000010ULL);
  kernel_set_ucred_caps(-1, full_caps);
  eb_tile_log("authid raised to ShellCore (was 0x%llx)",
              (unsigned long long)old_authid);

  int err = -1;
  uint32_t handle = 0;
  int hrc = kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx",
                                 &handle);
  eb_tile_log("kernel_dynlib_handle rc=%d handle=0x%08x", hrc,
              (unsigned)handle);
  if (hrc != 0 || handle == 0) {
    int res = 0;
    eb_tile_log("calling LoadStartModule libSceAppInstUtil.sprx");
    int mid = sceKernelLoadStartModule(
        "/system/common/lib/libSceAppInstUtil.sprx", 0, NULL, 0,
        NULL, &res);
    eb_tile_log("LoadStartModule mid=%d res=%d", mid, res);
    hrc = kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx",
                               &handle);
    eb_tile_log("handle after load rc=%d handle=0x%08x", hrc,
                (unsigned)handle);
  }
  if (hrc == 0 && handle != 0) {
    int (*p_init)(void) = (int (*)(void))kernel_dynlib_resolve(
        -1, handle, EB_NID_INIT);
    int (*p_term)(void) = (int (*)(void))kernel_dynlib_resolve(
        -1, handle, EB_NID_TERMINATE);
    int (*p_title_dir)(const char *, const char *, void *) =
        (int (*)(const char *, const char *, void *))
            kernel_dynlib_resolve(-1, handle, EB_NID_TITLEDIR);
    int (*p_install_all)(void *) =
        (int (*)(void *))kernel_dynlib_resolve(
            -1, handle, EB_NID_INSTALLALL);
    eb_tile_log("resolve init=%p term=%p titledir=%p installall=%p",
                (void *)p_init, (void *)p_term,
                (void *)p_title_dir, (void *)p_install_all);
    if (p_init) {
      err = p_init();
      eb_tile_log("Initialize rc=0x%08x (%d)", err, err);
      if (!err) {
        if (p_title_dir) {
          err = p_title_dir("ELFB00001", "/user/app/", NULL);
          eb_tile_log("TitleDir rc=0x%08x (%d)", err, err);
        }
        if ((!p_title_dir || err) && p_install_all) {
          err = p_install_all(NULL);
          eb_tile_log("InstallAll rc=0x%08x (%d)", err, err);
        }
        if (p_term) {
          p_term();
          eb_tile_log("Terminate done");
        }
      }
    } else {
      eb_tile_log("abort: Initialize NID did not resolve");
    }
  } else {
    eb_tile_log("abort: libSceAppInstUtil.sprx not loadable");
  }

  kernel_set_ucred_authid(-1, old_authid);
  kernel_set_ucred_caps(-1, old_caps);
  eb_tile_log("authid/caps restored");

  char msg[192];
  if (!err) {
    eb_tile_write(EB_TILE_MARKER, "ELFB00001\n", 10);
    eb_tile_log("=== tile registered ELFB00001 ===");
    snprintf(msg, sizeof msg,
             "Elf Bucket tile registered - check the Media tab");
    log_add("Media tile ELFB00001 registered");
  } else {
    eb_tile_log("=== tile failed rc=0x%08x ===", err);
    snprintf(msg, sizeof msg,
             "Elf Bucket tile failed rc=0x%08x - check "
             "/data/elf-bucket-tile-install.log", err);
    log_add("Media tile registration failed (rc=0x%08x)", err);
  }
  notify(msg);
  if (eb_tile_logf) fclose(eb_tile_logf);
  eb_tile_logf = NULL;
  return NULL;
}

/* Detached, explicit 1MB stack (hasher lesson: default payload
   thread stacks are small). Failure to start is not fatal. */
static int eb_start_tile_install(void) {
  pthread_t th;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 1024 * 1024);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  int rc = pthread_create(&th, &attr, eb_tile_thread, NULL);
  pthread_attr_destroy(&attr);
  return rc;
}
