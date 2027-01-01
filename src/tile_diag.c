/* Elf Bucket tile diagnostic installer (FW 14.00 safe).
   Writes every step + rc to /data/elf-bucket-tile-diag.log so the
   result can be read back over FTP instead of relying on TV
   notifications.

   Real-console FW 14.00 notes:
   - Static linking -lSceAppInstUtil kills the old installer before main().
   - sceKernelLoadStartModule("/system/common/lib/libSceAppInstUtil.sprx")
     hangs before returning (process stuck in STOP).
   - sceAppInstUtilAppInstallTitleDir is not offered on FW 12+.

   So this diagnostic performs a read-only kernel_dynlib_handle() check
   first without calling sceKernelLoadStartModule(). Only if the module
   is already mapped does it attempt symbol/NID resolution and
   sceAppInstUtilAppInstallAll(NULL). */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ps5/kernel.h>

typedef struct { char useless1[45]; char message[3075]; } notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
int sceKernelDlsym(int, const char *, void **);

typedef int (*appinst_init_fn)(void);
typedef int (*appinst_all_fn)(void *);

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
static void statlog(const char *tag, const char *path) {
  struct stat st;
  if (stat(path, &st) == 0)
    logf_("%s stat %s ok size=%lld mode=%o", tag, path,
          (long long)st.st_size, (unsigned)st.st_mode);
  else
    logf_("%s stat %s FAIL errno=%d %s", tag, path, errno, strerror(errno));
}

int main(void) {
  int32_t rrc = kernel_set_proc_rootdir(getpid(), kernel_get_root_vnode());
  g_log = fopen("/data/elf-bucket-tile-diag.log", "a");
  logf_("=== tile diag start pid=%d rootdir rc=%d", (int)getpid(), (int)rrc);

  statlog("post-rootdir", "/user/app/ELFB00001/sce_sys/param.json");
  statlog("post-rootdir", "/user/app/ELFB00001/sce_sys/icon0.png");
  statlog("post-rootdir", "/system_ex/app/ELFB00001/sce_sys/param.json");
  statlog("post-rootdir", "/system_ex/app/ELFB00001/sce_sys/icon0.png");
  statlog("post-rootdir", "/user/app/VTUN00001/sce_sys/param.json");
  statlog("post-rootdir", "/system/common/lib/libSceAppInstUtil.sprx");

  /* Read-only check: avoid full-path sceKernelLoadStartModule() which
     hangs in STOP on PS5 FW 14.00. */
  uint32_t handle = 0;
  int hrc = kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle);
  logf_("kernel_dynlib_handle libSceAppInstUtil.sprx rc=%d handle=0x%08x",
        hrc, (unsigned)handle);
  if (hrc != 0 || handle == 0) {
    logf_("abort: libSceAppInstUtil.sprx is not mapped in this process "
          "(skipping LoadStartModule to avoid FW 14.00 STOP hang)");
    notify("Elf Bucket tile diag: AppInstUtil not mapped, log written");
    close_log();
    return -1;
  }

  appinst_init_fn p_init = NULL;
  appinst_all_fn p_all = NULL;
  int d1 = sceKernelDlsym((int)handle, "sceAppInstUtilInitialize",
                          (void **)&p_init);
  int d2 = sceKernelDlsym((int)handle, "sceAppInstUtilAppInstallAll",
                          (void **)&p_all);
  logf_("sceKernelDlsym Initialize rc=%d fn=%p InstallAll rc=%d fn=%p",
        d1, (void *)p_init, d2, (void *)p_all);
  if (!p_init || !p_all) {
    logf_("abort: resolve failed");
    notify("Elf Bucket tile diag: resolve failed, log written");
    close_log();
    return -1;
  }

  logf_("calling sceAppInstUtilInitialize");
  int err = p_init();
  logf_("Initialize rc=0x%08x (%d)", err, err);
  if (err) {
    logf_("abort: init failed");
    notify("Elf Bucket tile diag: init failed, log written");
    close_log();
    return -1;
  }

  logf_("calling sceAppInstUtilAppInstallAll(NULL)");
  err = p_all(NULL);
  logf_("InstallAll rc=0x%08x (%d)", err, err);
  logf_("=== tile diag done");
  close_log();

  char msg[160];
  snprintf(msg, sizeof msg,
           "Elf Bucket tile diag done: InstallAll rc=0x%08x - check Media",
           err);
  notify(msg);
  return err ? -1 : 0;
}
