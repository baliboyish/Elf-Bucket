/* Elf Bucket media-tile installer (debug): registers ELFB00001 like
   ViceTuner VTUN00001. ViceTuner uses sceAppInstUtilAppInstallAll(0);
   AppInstallTitleDir is not offered on FW 12+. Tile files are placed
   first via FTP; this payload only registers + notifies each rc. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
typedef struct { char useless1[45]; char message[3075]; } notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
int sceAppInstUtilInitialize(void);
int sceAppInstUtilAppInstallTitleDir(const char *, const char *, void *);
int sceAppInstUtilAppInstallAll(int);
static void notify(const char *msg) {
  notify_request_t req; memset(&req, 0, sizeof req);
  strncpy(req.message, msg, sizeof req.message - 1);
  sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}
int main(void) {
  char msg[256];
  notify("Elf Bucket tile 1/4: installer start");
  sleep(1);
  int err = sceAppInstUtilInitialize();
  snprintf(msg, sizeof msg, "Elf Bucket tile 2/4: init rc=0x%08x", err);
  notify(msg); sleep(1);
  if (err) return -1;
  err = sceAppInstUtilAppInstallTitleDir("ELFB00001", "/user/app/", 0);
  snprintf(msg, sizeof msg, "Elf Bucket tile 3/4: TitleDir rc=0x%08x", err);
  notify(msg); sleep(1);
  if (!err) {
    notify("Elf Bucket tile 4/4: registered via TitleDir - check Media");
    return 0;
  }
  err = sceAppInstUtilAppInstallAll(0);
  snprintf(msg, sizeof msg,
           "Elf Bucket tile 4/4: InstallAll rc=0x%08x - check Media", err);
  notify(msg);
  return err ? -1 : 0;
}
