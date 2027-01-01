/* Elf Bucket phase 2 — unified ELF manager for PS5.
   Scans Payload Manager + AniketosHEN + HDD, groups sibling copies,
   identifies by SHA-256 / strings guess, shows running state, and
   starts/stops daemon payloads with anti-double protection.
   Start = send copy bytes to elfldr 127.0.0.1:9021. Stop = SIGKILL
   of an attributed daemon pid only; locked payloads (kstuff,
   AniketosHEN, bootstrapper) are never started or
   stopped here. Phone pairing is by QR code shown only on the TV
   (loopback): scanning stores a random session token on the phone,
   no typing. TV browser POSTs are waived on loopback with CSRF guards.
   v0.4.5: tile-thread fix. v0.4.4 dropped the
   SceSystemService/SceUserService link + UserService init
   together with auto-browser and STOPped inside
   LoadStartModule(AppInstUtil) on fresh install; v0.4.5 keeps
   the console-proven v0.4.3 load environment (libs linked,
   UserService initialized in the tile thread) while still
   never auto-opening the browser.
   v0.4.4 (user, 1 Jan 2027): starting from Payload Manager only
   starts the server + notification, no auto-open browser; the
   Media tile icon opens the UI. The process names itself
   "elf-bucket" (thr_set_name, the ftpsrv/pldmgr way). v0.4.2: one ELF
   only — the Media
   tile installer is merged in (src/tile.h): first run writes +
   registers ELFB00001 itself, in a detached thread after listen,
   so a tile failure never takes the bucket down. OpenLeonidaMenu
   is unlocked (manual Start/Stop like ViceTuner); only core ELFs
   (kstuff, AniketosHEN, bootstrapper, elfldr) stay locked/hidden.
   No upload, no autostart. LAN only. GPLv3+. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <time.h>
#include <unistd.h>

#include <ps5/kernel.h>
#include "core.h"
#include "sha256.h"
#include "ui.h"
#include "qrcodegen.h"

#define EB_PORT 8717
#define EB_ELFLDR_PORT 9021
/* Auto-opening the TV browser on start is OFF by default since
   v0.4.4 (user, 1 Jan 2027): Payload Manager start = running +
   notification only; the Media tile icon opens the UI.
   AUTO_BROWSER=1 restores the legacy auto-open build. */
#ifndef EB_AUTO_BROWSER
#define EB_AUTO_BROWSER 0
#endif
#define STRINGS_CAP (2u * 1024 * 1024)

/* ---------- phase 2 state: token, started-by, activity log ----------
   All in memory. Elf Bucket still writes nothing to the filesystem;
   a reboot forgets the token, the log and started-by records. */
static char g_token[33];           /* 32 hex, only inside TV QR code */
static int g_auth_fails;
static time_t g_auth_lock_until;

#define EB_MAX_STARTED 32
typedef struct {
  char copy_id[17];
  char group[64];
  char source[32];
  char filename[128];
  time_t started_at;
  int pid;                         /* observed pid, 0 = not seen yet */
} started_t;
static started_t g_started[EB_MAX_STARTED];
static int g_nstarted;

#define EB_MAX_LOG 40
typedef struct { time_t at; char text[224]; } log_entry_t;
static log_entry_t g_log[EB_MAX_LOG];
static int g_nlog;                 /* total entries ever (ring) */

static void log_add(const char *fmt, ...) {
  log_entry_t *e = &g_log[g_nlog % EB_MAX_LOG];
  e->at = time(NULL);
  va_list ap; va_start(ap, fmt);
  vsnprintf(e->text, sizeof e->text, fmt, ap);
  va_end(ap);
  g_nlog++;
}
static started_t *started_find_group(const char *group) {
  started_t *best = NULL;
  for (int i = 0; i < g_nstarted; i++)
    if (!strcmp(g_started[i].group, group) &&
        (!best || g_started[i].started_at > best->started_at))
      best = &g_started[i];
  return best;
}

/* ---------- hash/guess cache (in memory only, nothing written) ---------- */
typedef struct {
  char path[512]; uint64_t size; int64_t mtime;
  char sha256[65]; int hashed;
  char identity[64]; char version[64]; int guessed; int guess_done;
} cache_t;
static cache_t g_cache[EB_MAX_COPIES];
static int g_ncache;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static cache_t *cache_find(const char *path, uint64_t size, int64_t mtime) {
  for (int i = 0; i < g_ncache; i++)
    if (!strcmp(g_cache[i].path, path) && g_cache[i].size == size &&
        g_cache[i].mtime == mtime)
      return &g_cache[i];
  return NULL;
}
static cache_t *cache_get(const eb_copy_t *c) { /* caller holds lock */
  cache_t *e = cache_find(c->path, c->size, c->mtime);
  if (e) return e;
  if (g_ncache >= EB_MAX_COPIES) return NULL;
  e = &g_cache[g_ncache++];
  memset(e, 0, sizeof *e);
  strncpy(e->path, c->path, sizeof e->path - 1);
  e->size = c->size; e->mtime = c->mtime;
  return e;
}

/* Hash one file. The read buffer is heap-allocated on purpose: the
   previous 64 KB stack buffer made hasher_thread's frame ~66 KB,
   which likely overflowed the payload thread's default stack and
   killed the whole process (console test 31 Dec: debug step 3/6
   seen, 4/6 never reached). Keep thread frames tiny. */
static int hash_file(const char *path, char digest[65]) {
  digest[0] = 0;
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  unsigned char *buf = malloc(16384);
  if (!buf) { fclose(f); return -1; }
  eb_sha256_t s; eb_sha256_init(&s);
  size_t r;
  while ((r = fread(buf, 1, 16384, f)) > 0)
    eb_sha256_update(&s, buf, r);
  fclose(f);
  free(buf);
  eb_sha256_final(&s, digest);
  return 0;
}
static int g_hasher_ok;
/* Background hasher: lazy, so a 60 MB orbit-store never blocks the UI.
   Started only AFTER bind/listen + final notification, so even a
   hasher failure can never take the server down before it is up. */
static void *hasher_thread(void *arg) {
  (void)arg;
  for (;;) {
    char path[512] = {0}; uint64_t size = 0; int64_t mtime = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_ncache; i++)
      if (!g_cache[i].hashed) {
        strncpy(path, g_cache[i].path, sizeof path - 1);
        size = g_cache[i].size; mtime = g_cache[i].mtime; break;
      }
    pthread_mutex_unlock(&g_lock);
    if (!path[0]) { sleep(2); continue; }
    char digest[65] = {0};
    hash_file(path, digest);
    pthread_mutex_lock(&g_lock);
    cache_t *e = cache_find(path, size, mtime);
    if (e) { strncpy(e->sha256, digest, sizeof e->sha256 - 1); e->hashed = 1; }
    pthread_mutex_unlock(&g_lock);
  }
  return NULL;
}
static int start_hasher(void) {
  pthread_attr_t attr;
  if (pthread_attr_init(&attr)) return -1;
  /* Explicit generous stack: never trust the payload default. */
  pthread_attr_setstacksize(&attr, 1024 * 1024);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_t th;
  int rc = pthread_create(&th, &attr, hasher_thread, NULL);
  pthread_attr_destroy(&attr);
  g_hasher_ok = (rc == 0);
  return rc;
}

/* ---------- scanner ---------- */
static int has_elf_ext(const char *name) {
  size_t n = strlen(name);
  return n > 4 && !strcasecmp(name + n - 4, ".elf");
}
static void add_copy(eb_copy_t *copies, int *n, const char *path,
                     const char *filename, eb_source_t src,
                     const struct stat *st, int ghost) {
  /* Elf Bucket never lists itself (user, 31 Dec). */
  if (eb_is_self_copy(path, filename)) return;
  if (*n >= EB_MAX_COPIES) return;
  eb_copy_t *c = &copies[(*n)++];
  memset(c, 0, sizeof *c);
  strncpy(c->path, path, sizeof c->path - 1);
  strncpy(c->filename, filename, sizeof c->filename - 1);
  c->source = src; c->ghost = ghost;
  if (st) { c->size = (uint64_t)st->st_size; c->mtime = (int64_t)st->st_mtime; }
}
static void scan_flat(eb_copy_t *copies, int *n, const char *dir,
                      eb_source_t src) {
  DIR *d = opendir(dir); if (!d) return;
  struct dirent *dp;
  while ((dp = readdir(d))) {
    if (!has_elf_ext(dp->d_name)) continue;
    char path[512]; snprintf(path, sizeof path, "%s/%s", dir, dp->d_name);
    struct stat st; if (stat(path, &st) || !S_ISREG(st.st_mode)) continue;
    add_copy(copies, n, path, dp->d_name, src, &st, 0);
  }
  closedir(d);
}
/* Payload Manager: payloads/{local,repo}/<slug>/ ELF files (+ meta.json ghost) */
static void scan_pldmgr(eb_copy_t *copies, int *n) {
  const char *roots[] = {"/data/pldmgr/payloads/local",
                         "/data/pldmgr/payloads/repo", NULL};
  for (int r = 0; roots[r]; r++) {
    DIR *d = opendir(roots[r]); if (!d) continue;
    struct dirent *dp;
    while ((dp = readdir(d))) {
      if (dp->d_name[0] == '.') continue;
      char slugdir[512];
      snprintf(slugdir, sizeof slugdir, "%s/%s", roots[r], dp->d_name);
      struct stat st;
      if (stat(slugdir, &st)) continue;
      if (!S_ISDIR(st.st_mode)) {
        if (has_elf_ext(dp->d_name))
          add_copy(copies, n, slugdir, dp->d_name, EB_SRC_PLDMGR, &st, 0);
        continue;
      }
      int before = *n;
      scan_flat(copies, n, slugdir, EB_SRC_PLDMGR);
      if (*n == before) { /* ghost entry: meta.json without its .elf */
        char meta[512]; snprintf(meta, sizeof meta, "%s/meta.json", slugdir);
        if (!stat(meta, &st))
          add_copy(copies, n, slugdir, dp->d_name, EB_SRC_PLDMGR, NULL, 1);
      }
    }
    closedir(d);
  }
}
static int scan_all(eb_copy_t *copies) {
  int n = 0;
  scan_pldmgr(copies, &n);
  /* AniketosHEN payloads only — assets/ and update/ are HEN internals,
     deliberately never scanned. */
  scan_flat(copies, &n, "/data/AniketosHEN_2.0/payloads", EB_SRC_HEN);
  for (int i = 0; i < 8; i++) {
    char dir[64]; snprintf(dir, sizeof dir, "/mnt/usb%d/Payloads", i);
    scan_flat(copies, &n, dir, EB_SRC_HDD);
  }
  return n;
}

/* Identify copies using cache; strings sample read once per file. */
static void identify_all(eb_copy_t *copies, int n) {
  for (int i = 0; i < n; i++) {
    eb_copy_t *c = &copies[i];
    if (c->ghost) { c->badge = EB_BADGE_UNKNOWN; continue; }
    pthread_mutex_lock(&g_lock);
    cache_t *e = cache_get(c);
    char sha[65] = {0}; int hashed = 0, guess_done = 0, guessed = 0;
    char gid[64] = {0}, gver[64] = {0};
    if (e) {
      strncpy(sha, e->sha256, sizeof sha - 1); hashed = e->hashed;
      guess_done = e->guess_done; guessed = e->guessed;
      strncpy(gid, e->identity, sizeof gid - 1);
      strncpy(gver, e->version, sizeof gver - 1);
    }
    pthread_mutex_unlock(&g_lock);
    if (!hashed && !g_hasher_ok && c->size <= 16u * 1024 * 1024) {
      /* No hasher thread: hash small files inline once (cached), so
         badges still work; big files stay Identifying/unknown rather
         than blocking the UI. */
      char digest[65] = {0};
      hash_file(c->path, digest);
      pthread_mutex_lock(&g_lock);
      e = cache_get(c);
      if (e) {
        strncpy(e->sha256, digest, sizeof e->sha256 - 1);
        e->hashed = 1;
      }
      pthread_mutex_unlock(&g_lock);
      strncpy(sha, digest, sizeof sha - 1);
      hashed = 1;
    }
    if (hashed) strncpy(c->sha256, sha, sizeof c->sha256 - 1);
    if (eb_identity_by_hash(c->sha256)) { eb_identify(c, NULL, 0); continue; }
    if (guess_done) {
      if (guessed) {
        strncpy(c->identity, gid, sizeof c->identity - 1);
        strncpy(c->version, gver, sizeof c->version - 1);
        c->badge = EB_BADGE_STRINGS;
        const eb_string_rule_t *r = NULL;
        for (int k = 0; EB_STRING_RULES[k].needle; k++)
          if (!strcasecmp(EB_STRING_RULES[k].name, gid)) { r = &EB_STRING_RULES[k]; break; }
        if (r) { c->locked = r->locked; c->stoppable = r->stoppable; }
      } else {
        c->badge = hashed ? EB_BADGE_UNKNOWN : EB_BADGE_IDENTIFYING;
      }
      continue;
    }
    /* First sight: bounded strings sample (never the whole 60 MB). */
    unsigned char *sample = malloc(STRINGS_CAP);
    size_t got = 0;
    FILE *f = sample ? fopen(c->path, "rb") : NULL;
    if (f) { got = fread(sample, 1, STRINGS_CAP, f); fclose(f); }
    eb_identify(c, sample, got);
    pthread_mutex_lock(&g_lock);
    e = cache_get(c);
    if (e) {
      e->guess_done = 1;
      e->guessed = (c->badge == EB_BADGE_STRINGS);
      strncpy(e->identity, c->identity, sizeof e->identity - 1);
      strncpy(e->version, c->version, sizeof e->version - 1);
    }
    pthread_mutex_unlock(&g_lock);
    free(sample);
    if (!hashed && c->badge == EB_BADGE_UNKNOWN)
      c->badge = EB_BADGE_IDENTIFYING;
  }
}

/* ---------- procwatch ---------- */
static int proc_snapshot(eb_proc_t *procs, int max) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
  size_t buf_size = 0;
  if (sysctl(mib, 4, NULL, &buf_size, NULL, 0)) return 0;
  void *buf = malloc(buf_size);
  if (!buf) return 0;
  if (sysctl(mib, 4, buf, &buf_size, NULL, 0)) { free(buf); return 0; }
  int n = 0;
  for (char *ptr = buf; ptr < (char *)buf + buf_size && n < max;) {
    struct kinfo_proc *ki = (struct kinfo_proc *)ptr;
    if (!ki->ki_structsize) break;
    ptr = (char *)ptr + ki->ki_structsize;
    procs[n].pid = ki->ki_pid;
    procs[n].stat = ki->ki_stat;
    strncpy(procs[n].comm, ki->ki_comm, sizeof procs[n].comm - 1);
    procs[n].comm[sizeof procs[n].comm - 1] = 0;
    n++;
  }
  free(buf);
  return n;
}
/* Honest running match lives in core.h (eb_attribute_running):
   process-name match only, source not certain, one pid claimed by
   exactly one group — verified identity beats strings guess. */

/* ---------- JSON state ---------- */
typedef struct { char *buf; size_t len, cap; } sbuf_t;
static void sb_put(sbuf_t *s, const char *txt) {
  size_t n = strlen(txt);
  if (s->len + n + 1 > s->cap) {
    s->cap = (s->len + n + 1) * 2;
    s->buf = realloc(s->buf, s->cap);
  }
  memcpy(s->buf + s->len, txt, n + 1); s->len += n;
}
static void sb_json_str(sbuf_t *s, const char *txt) {
  sb_put(s, "\"");
  for (const char *p = txt; *p; p++) {
    char tmp[8];
    if (*p == '"' || *p == '\\') snprintf(tmp, sizeof tmp, "\\%c", *p);
    else if ((unsigned char)*p < 0x20) snprintf(tmp, sizeof tmp, "\\u%04x", *p);
    else snprintf(tmp, sizeof tmp, "%c", *p);
    sb_put(s, tmp);
  }
  sb_put(s, "\"");
}
/* One fresh snapshot for state AND for every action decision: the
   server never trusts the client's view of what is running. Static
   buffers — the accept loop is single-threaded, actions included,
   which also serializes rapid toggles. */
static eb_copy_t g_copies[EB_MAX_COPIES];
static eb_group_t g_groups[EB_MAX_GROUPS];
static eb_proc_t g_procs[EB_MAX_PROCS];
static int g_group_pid[EB_MAX_GROUPS];
static int g_ncopies, g_ngroups;

static void take_snapshot(void) {
  g_ncopies = scan_all(g_copies);
  identify_all(g_copies, g_ncopies);
  /* Second layer: a renamed self copy identified by its banner. */
  g_ncopies = eb_filter_self(g_copies, g_ncopies);
  g_ngroups = eb_group_copies(g_copies, g_ncopies, g_groups);
  int np = proc_snapshot(g_procs, EB_MAX_PROCS);
  eb_attribute_running(g_copies, g_groups, g_ngroups, g_procs, np,
                       g_group_pid);
  /* Refresh observed pids for things Elf Bucket itself started. */
  for (int g = 0; g < g_ngroups; g++) {
    if (!g_group_pid[g]) continue;
    started_t *st = started_find_group(g_groups[g].name);
    if (st && !st->pid) st->pid = g_group_pid[g];
  }
}

static char *build_state_json(void) {
  take_snapshot();
  eb_copy_t *copies = g_copies;
  eb_group_t *groups = g_groups;
  int *group_pid = g_group_pid;
  int ng = g_ngroups;
  sbuf_t s = {0};
  sb_put(&s, "{\"app\":\"Elf Bucket\",\"phase\":2,\"read_only\":false,"
             "\"groups\":[");
  int shown_groups = 0;
  for (int g = 0; g < ng; g++) {
    /* Core ELFs (AniketosHEN, bootstrapper, kstuff family,
       elfldr/elfloader) are hidden from the bucket — display only.
       They stay in the snapshot so Start/Stop naming one is still
       refused server-side. "Core ELFs are hidden — so your system
       does not kernel panic." */
    if (eb_group_is_core(copies, &groups[g])) continue;
    int pid = group_pid[g];
    char tmp[256];
    if (shown_groups++) sb_put(&s, ",");
    sb_put(&s, "{\"name\":"); sb_json_str(&s, groups[g].name);
    started_t *st = started_find_group(groups[g].name);
    int is_hen = eb_group_is_hen(copies, &groups[g]);
    int is_boot = eb_group_is_bootstrapper(copies, &groups[g]);
    int uncertain = is_hen && !pid;
    snprintf(tmp, sizeof tmp,
             ",\"running\":%s,\"pid\":%d,\"detection\":\"%s\","
             "\"uncertain\":%s,\"version_spread\":%s,"
             "\"guessed_grouping\":%s,\"locked\":%s,\"stoppable\":%s,"
             "\"started_by_bucket\":%s,\"note\":",
             pid ? "true" : "false", pid,
             pid ? "detected_running" : "not_detected",
             uncertain ? "true" : "false",
             groups[g].version_spread ? "true" : "false",
             groups[g].guessed_grouping ? "true" : "false",
             eb_group_locked(copies, &groups[g]) ? "true" : "false",
             eb_group_stoppable(copies, &groups[g]) ? "true" : "false",
             (pid && st) ? "true" : "false");
    sb_put(&s, tmp);
    if (pid && st) {
      char note[224];
      snprintf(note, sizeof note,
               "Running (pid %d) — started by Elf Bucket from %s "
               "(%s).", pid, st->source, st->filename);
      sb_json_str(&s, note);
    } else if (is_hen && !pid) {
      char note[320];
      int ppid = eb_pldmgr_pid(copies, groups, ng, group_pid);
      if (ppid)
        snprintf(note, sizeof note,
                 "Not detected running — Elf Bucket cannot directly "
                 "detect the AniketosHEN core. pldmgr (pid %d) is "
                 "running, which indicates the HEN/Toolbox is up, "
                 "so Start is refused for safety.", ppid);
      else
        snprintf(note, sizeof note,
                 "Not detected running — Elf Bucket cannot directly "
                 "detect the AniketosHEN core, so Start is refused "
                 "for safety.");
      sb_json_str(&s, note);
    } else if (is_boot && !pid) {
      sb_json_str(&s,
                  "Not detected running. Bootstrapper is a one-shot "
                  "jailbreak payload, so Start is refused for safety.");
    } else if (pid) {
      char note[192];
      snprintf(note, sizeof note,
               "Running (pid %d) — matched by process name, so which "
               "sibling copy it came from is not certain.", pid);
      sb_json_str(&s, note);
    } else sb_put(&s, "null");
    sb_put(&s, ",\"copies\":[");
    for (int k = 0; k < groups[g].ncopies; k++) {
      const eb_copy_t *c = &copies[groups[g].copies[k]];
      if (k) sb_put(&s, ",");
      char cid[17]; eb_copy_id(c, cid);
      sb_put(&s, "{\"id\":"); sb_json_str(&s, cid);
      sb_put(&s, ",\"source\":"); sb_json_str(&s, eb_source_name(c->source));
      sb_put(&s, ",\"path\":"); sb_json_str(&s, c->path);
      sb_put(&s, ",\"filename\":"); sb_json_str(&s, c->filename);
      sb_put(&s, ",\"identity\":"); sb_json_str(&s, c->identity);
      sb_put(&s, ",\"version\":"); sb_json_str(&s, c->version);
      sb_put(&s, ",\"badge\":"); sb_json_str(&s, eb_badge_name(c->badge));
      sb_put(&s, ",\"sha256\":"); sb_json_str(&s, c->sha256);
      int no_start = eb_group_locked(copies, &groups[g]) || c->locked;
      snprintf(tmp, sizeof tmp, ",\"size\":%llu,\"locked\":%s,"
               "\"stoppable\":%s,\"ghost\":%s,\"startable\":%s,"
               "\"no_start\":%s,\"one_shot\":%s}",
               (unsigned long long)c->size, c->locked ? "true" : "false",
               c->stoppable ? "true" : "false", c->ghost ? "true" : "false",
               (c->ghost || no_start) ? "false" : "true",
               no_start ? "true" : "false",
               eb_is_one_shot(c) ? "true" : "false");
      sb_put(&s, tmp);
    }
    sb_put(&s, "]}");
  }
  sb_put(&s, "],\"activity\":[");
  int shown = g_nlog < EB_MAX_LOG ? g_nlog : EB_MAX_LOG;
  for (int i = 0; i < shown; i++) {
    /* Newest first. */
    log_entry_t *e = &g_log[(g_nlog - 1 - i) % EB_MAX_LOG];
    char tbuf[16] = "";
    struct tm tmv;
    if (localtime_r(&e->at, &tmv))
      strftime(tbuf, sizeof tbuf, "%H:%M:%S", &tmv);
    if (i) sb_put(&s, ",");
    sb_put(&s, "{\"time\":"); sb_json_str(&s, tbuf);
    sb_put(&s, ",\"text\":"); sb_json_str(&s, e->text);
    sb_put(&s, "}");
  }
  sb_put(&s, "]}");
  return s.buf;
}

/* ---------- phase 2 actions ---------- */
/* Send one copy's bytes to elfldr on loopback, exactly like an
   external inject but from inside. Heap buffer only — thread frames
   stay tiny (31 Dec stack lesson applies to main too). */
static int send_to_elfldr(const char *path, char *err, size_t errcap) {
  FILE *f = fopen(path, "rb");
  if (!f) { snprintf(err, errcap, "cannot open file"); return -1; }
  unsigned char magic[4];
  size_t mg = fread(magic, 1, 4, f);
  if (!eb_is_elf_magic(magic, mg)) {
    fclose(f);
    snprintf(err, errcap, "not an ELF file, nothing sent");
    return -1;
  }
  rewind(f);
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) { fclose(f); snprintf(err, errcap, "socket failed"); return -1; }
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET;
  a.sin_port = htons(EB_ELFLDR_PORT);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(fd, (struct sockaddr *)&a, sizeof a)) {
    snprintf(err, errcap, "elfldr 127.0.0.1:%d not reachable (errno %d)",
             EB_ELFLDR_PORT, errno);
    close(fd); fclose(f); return -1;
  }
  unsigned char *buf = malloc(16384);
  if (!buf) { close(fd); fclose(f); snprintf(err, errcap, "out of memory"); return -1; }
  size_t r; int ok = 1;
  while ((r = fread(buf, 1, 16384, f)) > 0) {
    size_t off = 0;
    while (off < r) {
      ssize_t w = write(fd, buf + off, r - off);
      if (w <= 0) { ok = 0; break; }
      off += (size_t)w;
    }
    if (!ok) break;
  }
  free(buf); fclose(f);
  shutdown(fd, SHUT_WR);            /* EOF: elfldr gets the whole ELF */
  close(fd);
  if (!ok) { snprintf(err, errcap, "send to elfldr failed midway"); return -1; }
  return 0;
}

static int find_copy_by_id(const char *id) {
  for (int i = 0; i < g_ncopies; i++) {
    char cid[17]; eb_copy_id(&g_copies[i], cid);
    if (!strcmp(cid, id)) return i;
  }
  return -1;
}
static char *action_reply(int *status, int code, const char *result,
                          const char *message) {
  *status = code;
  sbuf_t s = {0};
  sb_put(&s, "{\"ok\":"); sb_put(&s, code == 200 ? "true" : "false");
  sb_put(&s, ",\"result\":"); sb_json_str(&s, result);
  sb_put(&s, ",\"message\":"); sb_json_str(&s, message);
  sb_put(&s, "}");
  return s.buf;
}

static char *do_start(const char *body, int *status) {
  char id[64] = {0};
  if (!eb_json_get_string(body, "copy_id", id, sizeof id))
    return action_reply(status, 400, "bad_request",
                        "Missing copy_id.");
  take_snapshot();
  int ci = find_copy_by_id(id);
  if (ci < 0)
    return action_reply(status, 404, "not_found",
                        "That copy is no longer in the bucket. "
                        "Refresh and try again.");
  eb_copy_t *c = &g_copies[ci];
  int g = eb_group_index_of(g_groups, g_ngroups, ci);
  const char *gname = g >= 0 ? g_groups[g].name : c->filename;
  started_t *st = started_find_group(gname);
  long pending = -1;
  if (st && !st->pid) pending = (long)(time(NULL) - st->started_at);
  char msg[320];
  switch (eb_decide_start(g_copies, g_groups, g_ngroups, g_group_pid,
                          ci, pending)) {
    case EB_START_GHOST:
      snprintf(msg, sizeof msg,
               "%s is a ghost entry — its .elf file is missing, "
               "so there is nothing to run.", c->filename);
      log_add("Start refused: %s (ghost, file missing)", gname);
      return action_reply(status, 200, "ghost", msg);
    case EB_START_ALREADY:
      eb_already_message(st && st->pid ? st->source : NULL,
                         msg, sizeof msg);
      log_add("Start skipped: %s already running (pid %d)",
              gname, g_group_pid[g]);
      return action_reply(status, 200, "already_running", msg);
    case EB_START_PENDING:
      snprintf(msg, sizeof msg,
               "No need to run it again — Elf Bucket started %s "
               "just now; give it a moment to appear.", gname);
      log_add("Start skipped: %s just started by Elf Bucket", gname);
      return action_reply(status, 200, "already_running", msg);
    case EB_START_ONE_SHOT:
      snprintf(msg, sizeof msg,
               "%s is a one-shot jailbreak payload and is not "
               "detected running. Elf Bucket will not run it again "
               "for safety; restart the console to run it again.",
               gname);
      log_add("Start refused: %s is one-shot", gname);
      return action_reply(status, 200, "one_shot", msg);
    case EB_START_LOCKED:
      if (!strcasecmp(c->identity, "AniketosHEN"))
        eb_hen_refusal_message(
            eb_pldmgr_pid(g_copies, g_groups, g_ngroups, g_group_pid),
            msg, sizeof msg);
      else
        snprintf(msg, sizeof msg,
                 "No need to run %s from Elf Bucket — it attaches to "
                 "the kernel/game and re-running it can crash the "
                 "console. Start it from Payload Manager or the "
                 "Toolbox instead.", gname);
      log_add("Start refused: %s is locked", gname);
      return action_reply(status, 200, "locked", msg);
    case EB_START_OK:
      break;
  }
  char err[160] = {0};
  /* Copy fields out: snapshot buffers get reused by later scans. */
  char path[512], fname[128], source[32];
  strncpy(path, c->path, sizeof path - 1); path[sizeof path - 1] = 0;
  strncpy(fname, c->filename, sizeof fname - 1); fname[sizeof fname - 1] = 0;
  strncpy(source, eb_source_name(c->source), sizeof source - 1);
  source[sizeof source - 1] = 0;
  char gname_copy[64];
  strncpy(gname_copy, gname, sizeof gname_copy - 1);
  gname_copy[sizeof gname_copy - 1] = 0;
  if (send_to_elfldr(path, err, sizeof err)) {
    snprintf(msg, sizeof msg, "Could not start %s: %s.", fname, err);
    log_add("Start failed: %s — %s", gname_copy, err);
    return action_reply(status, 502, "start_failed", msg);
  }
  if (g_nstarted < EB_MAX_STARTED) {
    started_t *rec = &g_started[g_nstarted++];
    memset(rec, 0, sizeof *rec);
    strncpy(rec->copy_id, id, sizeof rec->copy_id - 1);
    strncpy(rec->group, gname_copy, sizeof rec->group - 1);
    strncpy(rec->source, source, sizeof rec->source - 1);
    strncpy(rec->filename, fname, sizeof rec->filename - 1);
    rec->started_at = time(NULL);
  }
  /* Brief poll so the reply can honestly say whether it showed up. */
  int seen_pid = 0;
  for (int i = 0; i < 10 && !seen_pid; i++) {
    usleep(300000);
    take_snapshot();
    for (int gg = 0; gg < g_ngroups; gg++)
      if (!strcmp(g_groups[gg].name, gname_copy) && g_group_pid[gg])
        seen_pid = g_group_pid[gg];
  }
  if (seen_pid) {
    snprintf(msg, sizeof msg, "Started %s from %s (pid %d).",
             gname_copy, source, seen_pid);
    log_add("Started %s from %s (pid %d)", gname_copy, source, seen_pid);
  } else {
    snprintf(msg, sizeof msg,
             "Sent %s from %s to elfldr. It has not appeared in the "
             "process table yet — some payloads attach quietly.",
             gname_copy, source);
    log_add("Started %s from %s (pid not seen yet)", gname_copy, source);
  }
  return action_reply(status, 200, "started", msg);
}

static char *do_stop(const char *body, int *status) {
  char id[64] = {0}, gname_in[64] = {0};
  int have_id = eb_json_get_string(body, "copy_id", id, sizeof id);
  int have_name = eb_json_get_string(body, "group", gname_in,
                                     sizeof gname_in);
  if (!have_id && !have_name)
    return action_reply(status, 400, "bad_request",
                        "Missing copy_id or group.");
  take_snapshot();
  int g = -1;
  if (have_id) {
    int ci = find_copy_by_id(id);
    if (ci >= 0) g = eb_group_index_of(g_groups, g_ngroups, ci);
  }
  if (g < 0 && have_name)
    for (int i = 0; i < g_ngroups; i++)
      if (!strcasecmp(g_groups[i].name, gname_in)) { g = i; break; }
  if (g < 0)
    return action_reply(status, 404, "not_found",
                        "That group is no longer in the bucket. "
                        "Refresh and try again.");
  char gname[64];
  strncpy(gname, g_groups[g].name, sizeof gname - 1);
  gname[sizeof gname - 1] = 0;
  int pid = g_group_pid[g];
  char msg[320];
  switch (eb_decide_stop(g_copies, &g_groups[g], pid)) {
    case EB_STOP_NOT_RUNNING:
      snprintf(msg, sizeof msg, "%s is not running.", gname);
      return action_reply(status, 200, "not_running", msg);
    case EB_STOP_LOCKED:
      snprintf(msg, sizeof msg,
               "%s is locked — it attaches to the kernel/game and "
               "cannot be stopped. A restart is the only way off.",
               gname);
      log_add("Stop refused: %s is locked", gname);
      return action_reply(status, 200, "locked", msg);
    case EB_STOP_NOT_DAEMON:
      snprintf(msg, sizeof msg,
               "%s has no daemon process Elf Bucket can safely "
               "stop.", gname);
      log_add("Stop refused: %s is not a stoppable daemon", gname);
      return action_reply(status, 200, "not_stoppable", msg);
    case EB_STOP_OK:
      break;
  }
  if (pid <= 1 || pid == (int)getpid())
    return action_reply(status, 200, "not_stoppable",
                        "Refusing to stop that pid.");
  if (kill(pid, SIGKILL)) {
    snprintf(msg, sizeof msg, "Could not stop %s (pid %d, errno %d).",
             gname, pid, errno);
    log_add("Stop failed: %s pid %d errno %d", gname, pid, errno);
    return action_reply(status, 502, "stop_failed", msg);
  }
  int gone = 0;
  for (int i = 0; i < 10 && !gone; i++) {
    usleep(200000);
    if (kill(pid, 0) && errno == ESRCH) { gone = 1; break; }
    take_snapshot();
    gone = 1;
    for (int gg = 0; gg < g_ngroups; gg++)
      if (!strcmp(g_groups[gg].name, gname) && g_group_pid[gg] == pid)
        gone = 0;
  }
  /* Forget started-by for a group we just stopped. */
  for (int i = 0; i < g_nstarted; i++)
    if (!strcmp(g_started[i].group, gname)) g_started[i].pid = 0;
  if (gone) {
    snprintf(msg, sizeof msg, "Stopped %s (pid %d).", gname, pid);
    log_add("Stopped %s (pid %d)", gname, pid);
  } else {
    snprintf(msg, sizeof msg,
             "Sent stop to %s (pid %d), but it is still in the "
             "process table. Refresh in a moment.", gname, pid);
    log_add("Stop sent: %s pid %d still present", gname, pid);
  }
  return action_reply(status, 200, "stopped", msg);
}

/* ---------- tiny HTTP/1.0 server ---------- */
static void send_all(int fd, const char *buf, size_t len) {
  while (len) {
    ssize_t w = write(fd, buf, len);
    if (w <= 0) return;
    buf += w; len -= (size_t)w;
  }
}

/* LAN IPv4 of this console, detected not hardcoded: first private
   non-loopback interface address, else outbound-route source addr.
   Returns 1 and fills out, or 0 honestly when undetected. */
static int lan_ip(char *out, size_t cap) {
  struct ifaddrs *ifs = NULL;
  if (!getifaddrs(&ifs)) {
    for (struct ifaddrs *i = ifs; i; i = i->ifa_next) {
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
      if (i->ifa_flags & IFF_LOOPBACK) continue;
      uint32_t ip = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr);
      int priv = (ip >> 24) == 10 || (ip >> 24) == 192 ||
                 ((ip >> 24) == 172 && ((ip >> 16) & 0xf0) == 16);
      if (!priv) continue;
      snprintf(out, cap, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255,
               (ip >> 8) & 255, ip & 255);
      freeifaddrs(ifs);
      return 1;
    }
    freeifaddrs(ifs);
  }
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return 0;
  struct sockaddr_in dst = {0};
  dst.sin_family = AF_INET; dst.sin_port = htons(53);
  dst.sin_addr.s_addr = htonl(0x08080808u);
  int ok = 0;
  if (!connect(fd, (struct sockaddr *)&dst, sizeof dst)) {
    struct sockaddr_in me = {0}; socklen_t ml = sizeof me;
    if (!getsockname(fd, (struct sockaddr *)&me, &ml)) {
      uint32_t ip = ntohl(me.sin_addr.s_addr);
      if ((ip >> 24) != 127) {
        snprintf(out, cap, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255,
                 (ip >> 8) & 255, ip & 255);
        ok = 1;
      }
    }
  }
  close(fd);
  return ok;
}
static int pair_url(char *out, size_t cap) {
  char ip[32];
  if (!lan_ip(ip, sizeof ip)) return 0;
  snprintf(out, cap, "http://%s:%d/?t=%s", ip, EB_PORT, g_token);
  return 1;
}
/* QR SVG of the pairing URL. Caller must gate to loopback: the URL
   carries the session token. */
static char *pair_qr_svg(void) {
  char url[160];
  if (!pair_url(url, sizeof url)) return NULL;
  static uint8_t qr[qrcodegen_BUFFER_LEN_MAX];
  static uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
  if (!qrcodegen_encodeText(url, tmp, qr, qrcodegen_Ecc_MEDIUM,
                            qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                            qrcodegen_Mask_AUTO, true))
    return NULL;
  int n = qrcodegen_getSize(qr), scale = 6, border = 2;
  int dim = (n + border * 2) * scale;
  size_t cap = 1024 + (size_t)n * n * 48;
  char *svg = malloc(cap);
  if (!svg) return NULL;
  int off = snprintf(svg, cap,
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" "
    "viewBox=\"0 0 %d %d\"><rect width=\"100%%\" height=\"100%%\" "
    "fill=\"#fff\"/><path fill=\"#000\" d=\"", dim, dim, dim, dim);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (qrcodegen_getModule(qr, x, y))
        off += snprintf(svg + off, cap - (size_t)off,
                        "M%d %dh%dv%dh-%dz",
                        (x + border) * scale, (y + border) * scale,
                        scale, scale, scale);
  snprintf(svg + off, cap - (size_t)off, "\"/></svg>");
  return svg;
}
static void handle_client(int fd, int peer_is_loopback) {
  static char req[8192];
  ssize_t r = 0;
  /* Read until end of headers, then the Content-Length body. */
  while (r < (ssize_t)sizeof req - 1) {
    ssize_t k = read(fd, req + r, sizeof req - 1 - (size_t)r);
    if (k <= 0) break;
    r += k; req[r] = 0;
    char *hdr_end = strstr(req, "\r\n\r\n");
    if (!hdr_end) continue;
    char clen[32] = {0};
    long want = eb_header_get(req, "Content-Length", clen, sizeof clen)
                  ? atol(clen) : 0;
    if (want < 0) want = 0;
    if (want > 4096) want = 4096;
    if (r - (hdr_end + 4 - req) >= want) break;
  }
  if (r <= 0) return;
  req[r] = 0;
  char method[16] = {0}, path[512] = {0};
  sscanf(req, "%15s %511s", method, path);
  char *qm = strchr(path, '?'); if (qm) *qm = 0;
  char *body_start = strstr(req, "\r\n\r\n");
  const char *req_body = body_start ? body_start + 4 : "";
  const char *body; char *dyn = NULL; const char *ctype; int status = 200;
  if (!strcmp(method, "GET") &&
      (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {
    ctype = "text/html; charset=utf-8"; body = EB_UI_HTML;
  } else if (!strcmp(method, "GET") &&
             !strcmp(path, "/api/pair-qr.svg")) {
    if (!peer_is_loopback) {
      status = 403; ctype = "application/json";
      body = "{\"error\":\"QR is shown on the TV only\"}";
    } else {
      dyn = pair_qr_svg();
      if (dyn) { ctype = "image/svg+xml"; body = dyn; }
      else {
        status = 503; ctype = "application/json";
        body = "{\"error\":\"LAN address not detected\"}";
      }
    }
  } else if (!strcmp(method, "GET") &&
             !strcmp(path, "/api/pair-info")) {
    if (!peer_is_loopback) {
      status = 403; ctype = "application/json";
      body = "{\"error\":\"pairing info is shown on the TV only\"}";
    } else {
      char url[160]; char ip[32] = "";
      int have = pair_url(url, sizeof url);
      if (have) lan_ip(ip, sizeof ip);
      dyn = malloc(320);
      if (dyn) snprintf(dyn, 320,
        "{\"ok\":%s,\"ip\":\"%s\",\"url\":\"%s\"}",
        have ? "true" : "false", ip, have ? url : "");
      ctype = "application/json"; body = dyn ? dyn : "{}";
    }
  } else if (!strcmp(method, "GET") && !strcmp(path, "/api/state")) {
    ctype = "application/json"; dyn = build_state_json(); body = dyn;
  } else if (!strcmp(method, "GET") && !strcmp(path, "/api/health")) {
    ctype = "application/json";
    body = "{\"app\":\"Elf Bucket\",\"ok\":true}";
  } else if (!strcmp(method, "POST") &&
             (!strcmp(path, "/api/start") || !strcmp(path, "/api/stop"))) {
    ctype = "application/json";
    char given[64] = {0}, host[128] = {0}, origin[128] = {0},
         local_hdr[16] = {0};
    eb_header_get(req, "X-Bucket-Token", given, sizeof given);
    if (!given[0]) { /* cookie set by phone after QR scan */
      char cookie[256] = {0};
      if (eb_header_get(req, "Cookie", cookie, sizeof cookie)) {
        const char *cp = strstr(cookie, "eb_token=");
        if (cp) {
          cp += 9; size_t ci = 0;
          while (cp[ci] && cp[ci] != ';' && cp[ci] != ' ' &&
                 ci < sizeof given - 1) { given[ci] = cp[ci]; ci++; }
          given[ci] = 0;
        }
      }
    }
    eb_header_get(req, "Host", host, sizeof host);
    eb_header_get(req, "Origin", origin, sizeof origin);
    eb_header_get(req, "X-Bucket-Local", local_hdr, sizeof local_hdr);
    int local_ok = eb_local_post_ok(peer_is_loopback, host, origin,
                                    local_hdr);
    if (!local_ok && time(NULL) < g_auth_lock_until) {
      dyn = action_reply(&status, 429, "locked_out",
                         "Too many failed attempts. Wait a minute, then "
                         "scan the QR code on the TV again.");
    } else if (!local_ok && !eb_token_ok(g_token, given)) {
      if (++g_auth_fails >= 8) {
        g_auth_lock_until = time(NULL) + 60;
        g_auth_fails = 0;
        log_add("POST locked out for 60s after failed QR pairing attempts");
      }
      dyn = action_reply(&status, 401, "bad_token",
                         "This phone is not paired. Scan the QR code "
                         "shown on the TV to pair it.");
    } else {
      g_auth_fails = 0;
      dyn = !strcmp(path, "/api/start") ? do_start(req_body, &status)
                                        : do_stop(req_body, &status);
    }
    body = dyn;
  } else if (!strcmp(method, "GET") || !strcmp(method, "POST")) {
    status = 404; ctype = "application/json";
    body = "{\"error\":\"not found\"}";
  } else {
    status = 405; ctype = "application/json";
    body = "{\"error\":\"method not allowed\"}";
  }
  char head[256];
  const char *reason = status == 200 ? "OK" :
                       status == 400 ? "Bad Request" :
                       status == 401 ? "Unauthorized" :
                       status == 404 ? "Not Found" :
                       status == 405 ? "Method Not Allowed" :
                       status == 429 ? "Too Many Requests" : "Bad Gateway";
  int hn = snprintf(head, sizeof head,
    "HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
    "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
    status, reason, ctype, strlen(body));
  send_all(fd, head, (size_t)hn);
  send_all(fd, body, strlen(body));
  free(dyn);
}

typedef struct { char useless1[45]; char message[3075]; } notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

static void notify(const char *msg) {
  notify_request_t req; memset(&req, 0, sizeof req);
  strncpy(req.message, msg, sizeof req.message - 1);
  sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}
/* Debug build (-DEB_DEBUG=1): one notification per early step, so the
   last one seen on TV names the step that died. 1s apart so each
   notification is actually readable before the next replaces it. */
#ifdef EB_DEBUG
static void step_notify(const char *msg) { notify(msg); sleep(1); }
#else
static void step_notify(const char *msg) { (void)msg; }
#endif

#include "tile.h"

/* ---------- TV browser door (Media tile deeplink) ----------
   The Media tile ELFB00001 deeplinkUri is http://127.0.0.1:8717/,
   so clicking the icon opens the UI. Starting this ELF from
   Payload Manager does NOT auto-open the browser (v0.4.4): it
   only starts the server and notifies. EB_AUTO_BROWSER=1 keeps
   the legacy pldmgr-style auto-open for anyone who wants it. */
#if EB_AUTO_BROWSER
int sceUserServiceInitialize(void *);
int sceSystemServiceLaunchWebBrowser(const char *uri, void *);
static int launch_tv_browser(void) {
  static int user_svc_ready;
  if (!user_svc_ready) {
    int rc = sceUserServiceInitialize(0);
    if (rc) return rc;
    user_svc_ready = 1;
  }
  char url[64];
  snprintf(url, sizeof url, "http://127.0.0.1:%d/", EB_PORT);
  return sceSystemServiceLaunchWebBrowser(url, 0);
}
#endif /* EB_AUTO_BROWSER */
/* Is the thing already holding our port actually Elf Bucket? Used
   when a second click finds bind() busy, so it can calmly open
   the browser to the living instance instead of erroring. */
static int probe_running_bucket(void) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return 0;
  struct timeval tv = {2, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET;
  a.sin_port = htons(EB_PORT);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int ok = 0;
  if (!connect(fd, (struct sockaddr *)&a, sizeof a)) {
    const char *q = "GET /api/health HTTP/1.0\r\n"
                    "Host: 127.0.0.1:8717\r\n\r\n";
    if (write(fd, q, strlen(q)) > 0) {
      char buf[1024];
      size_t total = 0;
      while (total < sizeof buf - 1) {
        ssize_t r = read(fd, buf + total, sizeof buf - 1 - total);
        if (r <= 0) break;
        total += (size_t)r;
      }
      if (total > 0) {
        buf[total] = 0;
        ok = strstr(buf, "\"Elf Bucket\"") != NULL;
      }
    }
  }
  close(fd);
  return ok;
}

int main(void) {
  char dbg[256];
  /* Name ourselves in the process list instead of the generic
     payload.elf elfldr gives every injected payload (v0.4.4).
     thr_set_name(-1, ...) is how ftpsrv/pldmgr/klogsrv do it and
     what Payload Manager's active-process list reads (ki_comm /
     ki_tdname); setproctitle is declared in unistd.h but absent
     from the SDK stub libs, so also write the proctitle through
     the KERN_PROC_ARGS sysctl setproctitle itself uses. Both are
     best-effort: naming must never stop the bucket. */
  syscall(SYS_thr_set_name, -1, "elf-bucket");
  /* v0.4.5: the KERN_PROC_ARGS proctitle write from v0.4.4 is
     gone. thr_set_name alone proved the "elf-bucket" process
     name on console; writing argv memory is needless risk. */
  step_notify("Elf Bucket debug 0/6: main entered");
  signal(SIGPIPE, SIG_IGN);
  /* Escape the payload sandbox root so /data etc. are visible
     (same trick as the SDK list_files sample). */
  pid_t pid = getpid();
  int32_t root_rc = kernel_set_proc_rootdir(pid, kernel_get_root_vnode());
  snprintf(dbg, sizeof dbg, "Elf Bucket debug 1/6: rootdir rc=%d pid=%d",
           root_rc, (int)pid);
  step_notify(dbg);

  /* Strict single-instance guard before any socket/thread work.
     Keep lock_fd open for the lifetime of the server process; the
     kernel releases flock() automatically on crash, SIGKILL, or reboot. */
  int lock_fd = open("/data/elf-bucket.lock", O_CREAT | O_RDWR, 0644);
  if (lock_fd >= 0 && flock(lock_fd, LOCK_EX | LOCK_NB) != 0) {
    if (errno == EWOULDBLOCK || errno == EAGAIN) {
#if EB_AUTO_BROWSER
      if (!launch_tv_browser()) { close(lock_fd); _exit(0); }
#endif
      notify("Elf Bucket is already running — open it from the "
             "Media tab icon.");
      close(lock_fd);
      _exit(0);
    }
  }

#ifdef EB_DEBUG
  { /* Prove the scanner survives on console before any socket work. */
    static eb_copy_t dbg_copies[EB_MAX_COPIES];
    int found = scan_all(dbg_copies);
    snprintf(dbg, sizeof dbg, "Elf Bucket debug 2/6: scan ok, %d copies",
             found);
    step_notify(dbg);
  }
#endif

  /* Server first, hasher last: a hasher failure must never stop the
     bucket from coming up (31 Dec console test died at old step 3/6,
     the hasher, before socket). */
  int srv = socket(AF_INET, SOCK_STREAM, 0);
  int srv_errno = errno;
  snprintf(dbg, sizeof dbg, "Elf Bucket debug 3/6: socket fd=%d errno=%d",
           srv, srv_errno);
  step_notify(dbg);
  if (srv < 0) {
    snprintf(dbg, sizeof dbg, "Elf Bucket: socket failed, errno %d (%s)",
             srv_errno, strerror(srv_errno));
    notify(dbg);
    if (lock_fd >= 0) close(lock_fd);
    _exit(1);
  }
  int one = 1;
  setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in addr = {0};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(EB_PORT);
  int bind_rc = bind(srv, (struct sockaddr *)&addr, sizeof addr);
  snprintf(dbg, sizeof dbg, "Elf Bucket debug 4/6: bind %d rc=%d errno=%d",
           EB_PORT, bind_rc, errno);
  step_notify(dbg);
  if (bind_rc) {
    int bind_errno = errno;
    if (bind_errno == EADDRINUSE && probe_running_bucket()) {
      /* Second click while already running: not an error, and no
         auto-open browser (v0.4.4) — just notify calmly. */
      close(srv);
#if EB_AUTO_BROWSER
      if (!launch_tv_browser()) {
        if (lock_fd >= 0) close(lock_fd);
        _exit(0);
      }
#endif
      notify("Elf Bucket is already running — open it from the "
             "Media tab icon.");
      if (lock_fd >= 0) close(lock_fd);
      _exit(0);
    }
    close(srv);
    snprintf(dbg, sizeof dbg, "Elf Bucket: bind %d failed, errno %d (%s)",
             EB_PORT, bind_errno, strerror(bind_errno));
    notify(dbg);
    if (lock_fd >= 0) close(lock_fd);
    _exit(1);
  }
  int listen_rc = listen(srv, 8);
  snprintf(dbg, sizeof dbg, "Elf Bucket debug 5/6: listen rc=%d errno=%d",
           listen_rc, errno);
  step_notify(dbg);
  if (listen_rc) {
    close(srv);
    snprintf(dbg, sizeof dbg, "Elf Bucket: listen failed, errno %d (%s)",
             errno, strerror(errno));
    notify(dbg);
    if (lock_fd >= 0) close(lock_fd);
    _exit(1);
  }

  /* Pairing token: fresh every boot, only ever shown inside the
     QR code on the TV (loopback). Anyone on the LAN can look;
     starting/stopping needs a paired phone or the TV itself. */
  { unsigned char rb[16]; arc4random_buf(rb, sizeof rb);
    for (int i = 0; i < 16; i++)
      snprintf(g_token + i * 2, 3, "%02x", rb[i]); }
#if EB_AUTO_BROWSER
  snprintf(dbg, sizeof dbg,
           "Elf Bucket is running on port %d — opening it in the "
           "TV browser. Scan the QR code there to pair your phone. LAN only.",
           EB_PORT);
#else
  snprintf(dbg, sizeof dbg, "%s",
           "Elf Bucket is running — open it from the Media tab "
           "icon. Scan the QR code there to pair your phone. "
           "LAN only.");
#endif
  notify(dbg);
  log_add("Elf Bucket started (phase 2, port %d)", EB_PORT);

  int tile_rc = eb_start_tile_install();
  if (tile_rc) log_add("tile install thread failed rc=%d", tile_rc);
  int th_rc = start_hasher();
  snprintf(dbg, sizeof dbg, "Elf Bucket debug 6/6: hasher thread rc=%d",
           th_rc);
  step_notify(dbg);
  /* th_rc != 0 is not fatal: identify_all hashes small files inline. */

#if EB_AUTO_BROWSER
  /* Open the UI on the TV. Failure is not fatal: the server
     stays up for phone/LAN. */
  int brc = launch_tv_browser();
  if (brc) {
    snprintf(dbg, sizeof dbg,
             "Elf Bucket is on port %d, but opening the TV browser "
             "failed (rc=%d). Open http://127.0.0.1:%d/ from the PS5 "
             "browser, or scan the QR code there with a phone "
             "on the same Wi-Fi.",
             EB_PORT, brc, EB_PORT);
    notify(dbg);
    log_add("TV browser launch failed (rc=%d)", brc);
  } else {
    log_add("Opened Elf Bucket in the TV browser (127.0.0.1:%d)",
            EB_PORT);
  }
#else
  log_add("Started without auto-opening the browser; Media tile icon opens the UI");
#endif

  for (;;) {
    struct sockaddr_in peer = {0};
    socklen_t peer_len = sizeof peer;
    int fd = accept(srv, (struct sockaddr *)&peer, &peer_len);
    if (fd < 0) continue;
    uint32_t peer_ip = ntohl(peer.sin_addr.s_addr);
    handle_client(fd, (peer_ip >> 24) == 127);
    close(fd);
  }
  return 0;
}
