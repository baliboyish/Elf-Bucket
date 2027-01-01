/* Elf Bucket Media tile, merged into the one ELF (user, 1 Jan 2027:
   no separate installer ELF). On first run Elf Bucket writes its own
   tile files (param.json + pink bucket icon0.png, design shown to
   the user 31 Dec) under /user/app/ELFB00001/sce_sys/ and registers
   ELFB00001, so the Media tab icon opens http://127.0.0.1:8717/.
   Registration mirrors itsPLK/ps5-payload-manager app_installer.c
   and Agy's tile_installer.c fix: statically import ONLY
   sceAppInstUtilInitialize/Terminate/AppInstallAll; never statically
   reference AppInstallTitleDir (missing FW 12+, killed the ELF
   before main() on FW 14.00); resolve TitleDir dynamically (NID
   Wudg3Xe3heE), fall back to AppInstallAll(NULL); never
   sceKernelLoadStartModule the sprx (hangs STOP).
   Runs in a detached thread AFTER the server is listening: if
   registration hangs or fails, the bucket itself stays up and the
   Payload Manager door keeps working. A marker file makes it
   once-only; deleting the tile files re-arms it. Every step logs
   (fflush+fsync) to /data/elf-bucket-tile-install.log. */
#include "tile_icon.h"

int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);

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

  eb_tile_log("calling sceAppInstUtilInitialize()");
  int err = sceAppInstUtilInitialize();
  eb_tile_log("Initialize rc=0x%08x (%d)", err, err);
  if (!err) {
    int (*p_title_dir)(const char *, const char *, void *) = NULL;
    uint32_t handle = 0;
    int hrc = kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx",
                                   &handle);
    eb_tile_log("kernel_dynlib_handle rc=%d handle=0x%08x", hrc,
                (unsigned)handle);
    if (hrc == 0 && handle != 0) {
      p_title_dir = (int (*)(const char *, const char *, void *))
          kernel_dynlib_resolve(-1, handle, "Wudg3Xe3heE");
      eb_tile_log("resolve TitleDir fn=%p", (void *)p_title_dir);
    }
    if (p_title_dir) {
      err = p_title_dir("ELFB00001", "/user/app/", NULL);
      eb_tile_log("TitleDir rc=0x%08x (%d)", err, err);
    }
    if (!p_title_dir || err) {
      err = sceAppInstUtilAppInstallAll(NULL);
      eb_tile_log("InstallAll rc=0x%08x (%d)", err, err);
    }
    sceAppInstUtilTerminate();
    eb_tile_log("sceAppInstUtilTerminate() done");
  }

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
