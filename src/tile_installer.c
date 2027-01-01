/* Elf Bucket media-tile installer (FW 14.00 safe).
 * Mirrors itsPLK/ps5-payload-manager src/app_installer.c (PLDM00001):
 * - Statically imports ONLY sceAppInstUtilInitialize,
 *   sceAppInstUtilTerminate, and sceAppInstUtilAppInstallAll.
 * - Never statically references sceAppInstUtilAppInstallTitleDir
 *   (missing on FW 12+, kills the ELF before main() on FW 14.00).
 * - Never calls sceKernelLoadStartModule on libSceAppInstUtil.sprx
 *   (hangs in STOP on FW 14.00).
 * - Optionally resolves TitleDir (NID Wudg3Xe3heE) dynamically via
 *   kernel_dynlib_resolve(); falls back to sceAppInstUtilAppInstallAll(0).
 * - Logs every step with fflush()+fsync() to
 *   /data/elf-bucket-tile-install.log and does not delete existing files.
 *
 * Build separately from main Makefile (do NOT add -lSceAppInstUtil there):
 *   $(CC) -Wall -Werror -Os -o elf-bucket-tile-installer.elf \
 *         src/tile_installer.c -lSceAppInstUtil
 */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ps5/kernel.h>

typedef struct {
  char useless1[45];
  char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);

static FILE *g_log;

static void logf_(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  if (g_log) {
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    fflush(g_log);
    fsync(fileno(g_log));
  }
  va_end(ap);
}

static void close_log(void) {
  if (g_log) {
    fclose(g_log);
    g_log = NULL;
  }
}

static void notify(const char *msg) {
  notify_request_t req;
  memset(&req, 0, sizeof req);
  strncpy(req.message, msg, sizeof req.message - 1);
  sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}

static int check_file(const char *path) {
  struct stat st;
  if (stat(path, &st) == 0) {
    logf_("stat ok: %s size=%lld mode=%o", path,
          (long long)st.st_size, (unsigned)st.st_mode);
    return 0;
  }
  logf_("stat FAIL: %s errno=%d (%s)", path, errno, strerror(errno));
  return -1;
}

static int install_app(const char *title_id, const char *dir) {
  int (*p_title_dir)(const char *, const char *, void *) = NULL;
  const char *nid = "Wudg3Xe3heE";
  uint32_t handle = 0;

  int hrc = kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle);
  logf_("kernel_dynlib_handle libSceAppInstUtil.sprx rc=%d handle=0x%08x",
        hrc, (unsigned)handle);
  if (hrc == 0 && handle != 0) {
    p_title_dir = (int (*)(const char *, const char *, void *))
        kernel_dynlib_resolve(-1, handle, nid);
    logf_("kernel_dynlib_resolve TitleDir(%s) fn=%p", nid, (void *)p_title_dir);
  }

  if (p_title_dir) {
    logf_("calling sceAppInstUtilAppInstallTitleDir(%s, %s, NULL)",
          title_id, dir);
    int rc = p_title_dir(title_id, dir, NULL);
    logf_("TitleDir rc=0x%08x (%d)", rc, rc);
    if (rc == 0)
      return 0;
  }

  logf_("calling sceAppInstUtilAppInstallAll(NULL)");
  int rc = sceAppInstUtilAppInstallAll(NULL);
  logf_("InstallAll rc=0x%08x (%d)", rc, rc);
  return rc;
}

int main(void) {
  g_log = fopen("/data/elf-bucket-tile-install.log", "a");
  logf_("=== tile installer start pid=%d ===", (int)getpid());
  notify("Elf Bucket tile 1/4: installer start");

  int ok = 0;
  ok |= check_file("/user/app/ELFB00001/sce_sys/param.json");
  ok |= check_file("/user/app/ELFB00001/sce_sys/icon0.png");
  if (ok != 0) {
    logf_("abort: tile files missing under /user/app/ELFB00001/sce_sys/");
    notify("Elf Bucket tile: missing param.json or icon0.png");
    close_log();
    return -1;
  }

  logf_("calling sceAppInstUtilInitialize()");
  int err = sceAppInstUtilInitialize();
  logf_("Initialize rc=0x%08x (%d)", err, err);
  if (err != 0) {
    char msg[160];
    snprintf(msg, sizeof msg,
             "Elf Bucket tile 2/4: init failed rc=0x%08x", err);
    notify(msg);
    close_log();
    return -1;
  }

  err = install_app("ELFB00001", "/user/app/");
  sceAppInstUtilTerminate();
  logf_("sceAppInstUtilTerminate() done");

  char msg[160];
  if (err == 0) {
    logf_("=== tile installer success ===");
    snprintf(msg, sizeof msg,
             "Elf Bucket tile 4/4: registered ELFB00001 - check Media");
  } else {
    logf_("=== tile installer failed rc=0x%08x ===", err);
    snprintf(msg, sizeof msg,
             "Elf Bucket tile 4/4: failed rc=0x%08x - check log", err);
  }
  notify(msg);
  close_log();
  return err ? -1 : 0;
}
