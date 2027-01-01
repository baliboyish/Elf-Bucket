/* Elf Bucket core: identity, grouping, strings probe.
   Pure logic, no PS5 headers — host-unit-testable. GPLv3+ (SDK-linked). */
#ifndef ELF_BUCKET_CORE_H
#define ELF_BUCKET_CORE_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

#define EB_MAX_COPIES 256
#define EB_MAX_GROUPS 128

typedef enum { EB_SRC_PLDMGR, EB_SRC_HEN, EB_SRC_HDD, EB_SRC_INJECT } eb_source_t;
typedef enum { EB_BADGE_VERIFIED, EB_BADGE_STRINGS, EB_BADGE_UNKNOWN,
               EB_BADGE_IDENTIFYING } eb_badge_t;

typedef struct {
  char path[512];
  char filename[128];
  eb_source_t source;
  uint64_t size;
  int64_t mtime;
  char sha256[65];          /* "" until hashed */
  char identity[64];        /* e.g. "ftpsrv" */
  char version[64];         /* "" if unknown */
  eb_badge_t badge;
  int locked;               /* kernel/game-attached: never start/stop here */
  int stoppable;            /* daemon with own process (phase 2 info) */
  int ghost;                /* meta entry whose .elf is missing */
} eb_copy_t;

typedef struct {
  char name[64];
  int copies[EB_MAX_COPIES];
  int ncopies;
  int version_spread;
  int guessed_grouping;
} eb_group_t;

/* ---- identity DB seeded from manifest 2026-12-29 + Leonida inject ---- */
typedef struct { const char *sha256; const char *name; const char *version;
                 int locked; int stoppable; } eb_identity_t;
static const eb_identity_t EB_IDENTITY_DB[] = {
  {"1d159290460f1701d7f35a5871ed5e28db05f7d7f0705471a773aa7a2da05a3d","kstuff-ng-p2k","1.06.3",1,0},
  {"86ef057dfb1bbd787b0c8e8e9d388bb48a9a5ed6f142172c64031a5ba8cdd0d5","kstuff-ng","14.00-notf-fpkgp2-p3",1,0},
  {"9649e776996b52f683e9529be6c2aadd2813a4659d31de5ad98b6b33867604ea","bootstrapper","",1,0},
  {"ae28a25402ffa3d11edf0de835aab052d2514ac7b1a4b0a50c38ddb853b5986e","ShadowMountPlus","1.17beta13b",0,1},
  {"284783dbf014235c44904ed83a2900398576191ce49dc2ccdc258d802a35a673","ftpsrv","1.16.2-ng",0,1},
  {"ec3637ce619dadb31b15e117c5bb8e8ac5e974dfebf4fa6d5f79ea151549447c","ViceTuner","v2.4.4",0,1},
  {"b2d45751a3db4b33ec3ec991a2fd119491cd152613f02bec40027264a54ad7f0","PS5Upload","",0,1},
  {"37fd4bb57816d7e92665aa9bf0c67a6639012332be44b05c4810e4ae4b54ee07","orbit-store","",0,1},
  {"501549580beb71e1dd3aa888d1a85b5e7cff5ac752e564b1ea9b1cdf70ebfbec","orbit-store","29MB backup",0,1},
  {"71c1aca9216b83a59f5c8c79890900c29808686980c0692ceb556b692f7ecc79","OpenLeonidaMenu","v0.7.0",0,1},
  {NULL,NULL,NULL,0,0}
};
/* AniketosHEN full hash unknown yet (prefix 109dcf09 only) — scanner will
   compute it live; until then it falls to strings-guess. Deliberately not
   in the DB: a prefix is not a fingerprint. */

__attribute__((unused)) static const eb_identity_t *eb_identity_by_hash(const char *sha256) {
  if (!sha256 || strlen(sha256) != 64) return NULL;
  for (int i = 0; EB_IDENTITY_DB[i].sha256; i++)
    if (!strcasecmp(sha256, EB_IDENTITY_DB[i].sha256)) return &EB_IDENTITY_DB[i];
  return NULL;
}

/* ---- strings probe (guess layer) ----
   A payload's binary mentions OTHER payloads too: launchers name the
   payloads they can start (AniketosHEN/pldmgr mention kstuff, bfpilot
   mentions ftpsrv — live UI 31 Dec grouped all three wrong). So:
   self-name rules come first, and eb_strings_guess scores matches by
   needle length (longer = more specific) instead of first-match.
   "aniketoshen" (11) beats the "kstuff" (6) it merely mentions;
   "bfpilot" (7) beats "ftpsrv" (6); pldmgr/kstuff tie at 6 and the
   earlier self-name rule wins. Bare generic needles stay last. */
typedef struct { const char *needle; const char *name; const char *version;
                 int locked; int stoppable; } eb_string_rule_t;
static const eb_string_rule_t EB_STRING_RULES[] = {
  /* Own startup banner, longest needle: Elf Bucket's binary embeds
     the identity DB, so it mentions OpenLeonidaMenu (15) etc. — the
     banner (21) is what only Elf Bucket itself contains. */
  {"Elf Bucket is on port", "Elf Bucket", "",       0,1},
  {"elf-bucket",     "Elf Bucket",      "",          0,1},
  {"elf bucket",     "Elf Bucket",      "",          0,1},
  {"aniketoshen",    "AniketosHEN",     "",          1,0},
  {"bootstrapper",   "bootstrapper",    "",          1,0},
  {"pldmgr",         "pldmgr",          "",          0,1},
  {"bfpilot",        "bfpilot",         "",          0,1},
  {"openleonidamenu","OpenLeonidaMenu", "",          0,1},
  {"kstuff-ng-p2k",  "kstuff-ng-p2k",   "",          1,0},
  {"shadowmount",    "ShadowMountPlus", "",          0,1},
  {"1.16.2-ng",      "ftpsrv",          "1.16.2-ng", 0,1},
  {"orbit-store",    "orbit-store",     "",          0,1},
  {"orbit_store",    "orbit-store",     "",          0,1},
  {"vicetuner",      "ViceTuner",       "",          0,1},
  {"ps5upload",      "PS5Upload",       "",          0,1},
  {"nanodns",        "nanoDNS",         "",          0,1},
  {"ftpsrv",         "ftpsrv",          "",          0,1},
  {"kstuff",         "kstuff",          "",          1,0},
  {NULL,NULL,NULL,0,0}
};

/* Case-insensitive substring search over a binary buffer. */
static int eb_buf_contains_ci(const unsigned char *buf, size_t len,
                              const char *needle) {
  size_t n = strlen(needle);
  if (n == 0 || len < n) return 0;
  for (size_t i = 0; i + n <= len; i++) {
    size_t j = 0;
    while (j < n && tolower(buf[i+j]) == tolower((unsigned char)needle[j])) j++;
    if (j == n) return 1;
  }
  return 0;
}

/* Most specific match wins: longest needle; ties keep the earlier
   (self-name) rule. A mention of another payload is shorter than
   the payload's own name in every false-positive seen so far. */
static const eb_string_rule_t *eb_strings_guess(const unsigned char *buf,
                                                size_t len) {
  const eb_string_rule_t *best = NULL;
  size_t best_len = 0;
  for (int i = 0; EB_STRING_RULES[i].needle; i++) {
    size_t n = strlen(EB_STRING_RULES[i].needle);
    if (n > best_len && eb_buf_contains_ci(buf, len, EB_STRING_RULES[i].needle)) {
      best = &EB_STRING_RULES[i];
      best_len = n;
    }
  }
  return best;
}

/* Apply identification to a copy once its hash (maybe "") and a strings
   sample are known. Verified beats guess; guess never looks like fact. */
static void eb_identify(eb_copy_t *c, const unsigned char *sample,
                        size_t sample_len) {
  const eb_identity_t *id = eb_identity_by_hash(c->sha256);
  if (id) {
    strncpy(c->identity, id->name, sizeof c->identity - 1);
    strncpy(c->version, id->version, sizeof c->version - 1);
    c->badge = EB_BADGE_VERIFIED; c->locked = id->locked;
    c->stoppable = id->stoppable;
    return;
  }
  if (sample && sample_len) {
    const eb_string_rule_t *r = eb_strings_guess(sample, sample_len);
    if (r) {
      strncpy(c->identity, r->name, sizeof c->identity - 1);
      strncpy(c->version, r->version, sizeof c->version - 1);
      c->badge = EB_BADGE_STRINGS; c->locked = r->locked;
      c->stoppable = r->stoppable;
      return;
    }
  }
  c->identity[0] = 0; c->version[0] = 0;
  c->badge = c->sha256[0] ? EB_BADGE_UNKNOWN : EB_BADGE_IDENTIFYING;
}

/* ---- self-exclusion (user, 31 Dec: "exclude aja elf bucket punya
   kita") ----
   Elf Bucket must not list itself in its own bucket. Its binary
   embeds the identity DB, so on the live UI its own copy was guessed
   "OpenLeonidaMenu". Excluded is exactly itself, nothing else:
   a file named elf-bucket.elf in any door, anything under a slug
   directory named exactly elf-bucket (incl. that slug's ghost), or
   a copy identified as Elf Bucket (renamed copy, via its banner).
   Lookalikes stay: elf-bucket-backup.elf, an elf-bucket2/ slug, and
   the real OpenLeonidaMenu are other ELFs and remain listed. */
static int eb_path_has_segment_ci(const char *path, const char *segment) {
  if (!path || !segment) return 0;
  size_t slen = strlen(segment);
  for (const char *p = path; *p; p++) {
    if (p != path && p[-1] != '/') continue;
    size_t i = 0;
    while (i < slen && p[i] &&
           tolower((unsigned char)p[i]) ==
             tolower((unsigned char)segment[i]))
      i++;
    if (i == slen && (p[i] == '/' || p[i] == 0)) return 1;
  }
  return 0;
}
static int eb_is_self_copy(const char *path, const char *filename) {
  if (filename && !strcasecmp(filename, "elf-bucket.elf")) return 1;
  return eb_path_has_segment_ci(path, "elf-bucket");
}
/* Drop self copies after identification (identity layer). Compacts
   in place, returns the new count. Scanner skips path/name matches
   up front; this catches renamed copies identified by banner. */
static int eb_filter_self(eb_copy_t *copies, int n) {
  int out = 0;
  for (int i = 0; i < n; i++) {
    if (eb_is_self_copy(copies[i].path, copies[i].filename)) continue;
    if (!strcasecmp(copies[i].identity, "Elf Bucket")) continue;
    if (out != i) copies[out] = copies[i];
    out++;
  }
  return out;
}

/* ---- core category (user idea, 31 Dec) ----
   Jailbreak-foundation ELFs are hidden from the bucket: AniketosHEN,
   bootstrapper, the kstuff family, elfldr/elfloader. The bucket is
   only for managed ELFs (ftpsrv, nanoDNS, ViceTuner, Leonida menu,
   PS5Upload, ShadowMount, orbit-store, cheatrunner, pldmgr, ...).
   Hiding is display-only: core copies stay in the snapshot, so a
   forged/stale Start or Stop for a core copy is still refused
   server-side (eb_decide_start/stop below), never sent to elfldr.
   UI tip: "Core ELFs are hidden — so your system does not kernel
   panic." */
static int eb_filename_has_core_prefix(const char *filename) {
  static const char *prefixes[] = {
    "aniketoshen", "bootstrapper", "kstuff", "elfldr", "elfloader", NULL
  };
  if (!filename) return 0;
  for (int i = 0; prefixes[i]; i++) {
    size_t n = strlen(prefixes[i]);
    if (strncasecmp(filename, prefixes[i], n)) continue;
    char next = filename[n];
    if (!next || next == '-' || next == '_' || next == '.' ||
        (next >= '0' && next <= '9'))
      return 1;
  }
  return 0;
}
static int eb_is_core_copy(const eb_copy_t *c) {
  static const char *core_ids[] = {
    "AniketosHEN", "bootstrapper", "kstuff", "kstuff-ng",
    "kstuff-ng-p2k", "elfldr", "elfloader", "ELF loader", NULL
  };
  for (int i = 0; core_ids[i]; i++)
    if (!strcasecmp(c->identity, core_ids[i])) return 1;
  /* Unidentified/renamed-by-prefix core files (elfldr.elf has no
     identity rule on purpose: many binaries merely mention elfldr,
     so strings must not decide this — the filename does). */
  return eb_filename_has_core_prefix(c->filename);
}
static int __attribute__((unused)) eb_group_is_core(const eb_copy_t *copies,
                                                    const eb_group_t *g) {
  for (int k = 0; k < g->ncopies; k++)
    if (eb_is_core_copy(&copies[g->copies[k]])) return 1;
  return 0;
}

/* ---- grouping: hash > verified identity > guessed identity > solo ---- */
/* Variant identities that are one family: kstuff-ng-p2k is the new
   kstuff-ng, not a separate payload (user, 31 Dec). Group title is
   the family name; each copy still shows its own identity+version,
   and differing hashes flag version_spread. */
static const char *eb_family_of(const char *identity) {
  if (!strcasecmp(identity, "kstuff") ||
      !strcasecmp(identity, "kstuff-ng") ||
      !strcasecmp(identity, "kstuff-ng-p2k"))
    return "kstuff-ng";
  return identity;
}
/* Honesty rule (user correction, 31 Dec): Elf Bucket cannot directly
   detect the AniketosHEN core, so it must never claim AniketosHEN is
   RUNNING. pldmgr stays its own detected card; a running pldmgr only
   indicates the HEN/Toolbox is up. AniketosHEN is shown NOT DETECTED /
   uncertain, and its Start is still refused server-side for safety. */
static int eb_same_family(const eb_copy_t *a, const eb_copy_t *b,
                          int *guessed) {
  *guessed = 0;
  if (a->sha256[0] && b->sha256[0] && !strcasecmp(a->sha256, b->sha256))
    return 1;
  if (!a->identity[0] || !b->identity[0]) return 0;
  if (strcasecmp(eb_family_of(a->identity), eb_family_of(b->identity)))
    return 0;
  /* A strings guess never joins a SHA-verified family, in either
     direction: guessed identity is exactly how AniketosHEN/pldmgr
     landed in "kstuff" and bfpilot in "ftpsrv" on the live UI.
     Guessed copies may still group with other guessed copies. */
  if ((a->badge == EB_BADGE_VERIFIED) != (b->badge == EB_BADGE_VERIFIED))
    return 0;
  if (a->badge == EB_BADGE_STRINGS || b->badge == EB_BADGE_STRINGS)
    *guessed = 1;
  return 1;
}
/* Card title for an unidentified copy: filename without ".elf". */
static void eb_display_name_ctx(const eb_copy_t *c,
                                char *out, size_t cap) {
  const char *nm = c->identity[0] ? eb_family_of(c->identity) : c->filename;
  strncpy(out, nm, cap - 1);
  out[cap - 1] = 0;
  size_t n = strlen(out);
  if (!c->identity[0] && n > 4 && !strcasecmp(out + n - 4, ".elf"))
    out[n - 4] = 0;
}

static int eb_group_copies(const eb_copy_t *copies, int n, eb_group_t *groups) {
  int ng = 0;
  for (int i = 0; i < n; i++) {
    int placed = 0;
    for (int g = 0; g < ng && !placed; g++) {
      for (int k = 0; k < groups[g].ncopies; k++) {
        int guessed = 0;
        if (eb_same_family(&copies[i], &copies[groups[g].copies[k]], &guessed)) {
          groups[g].copies[groups[g].ncopies++] = i;
          if (guessed) groups[g].guessed_grouping = 1;
          placed = 1; break;
        }
      }
    }
    if (!placed && ng < EB_MAX_GROUPS) {
      eb_group_t *g = &groups[ng++];
      memset(g, 0, sizeof *g);
      eb_display_name_ctx(&copies[i], g->name, sizeof g->name);
      g->copies[g->ncopies++] = i;
      if (copies[i].badge == EB_BADGE_STRINGS) g->guessed_grouping = 1;
    }
  }
  for (int g = 0; g < ng; g++) {
    for (int k = 1; k < groups[g].ncopies; k++) {
      const eb_copy_t *a = &copies[groups[g].copies[0]];
      const eb_copy_t *b = &copies[groups[g].copies[k]];
      if (a->sha256[0] && b->sha256[0] && strcasecmp(a->sha256, b->sha256))
        groups[g].version_spread = 1;
      if (a->version[0] && b->version[0] && strcmp(a->version, b->version))
        groups[g].version_spread = 1;
    }
  }
  return ng;
}

/* ---- running attribution: one pid, one group ----
   Live UI 31 Dec claimed pid 84 on three cards (kstuff-ng, guessed
   "kstuff", kstuff-ng-p2k) because every identity truncated to the
   key "kstuff". Now candidates are scored — SHA-verified identity
   beats strings guess, longer/exacter identity beats a prefix key —
   and each pid is claimed by exactly one group, best score first.
   The group that really runs (verified kstuff-ng family) keeps the
   pid; a guessed lookalike gets nothing. */
#define EB_MAX_PROCS 512
#define EB_PROC_ZOMBIE 5   /* FreeBSD SZOMB: dead, awaiting reap */
typedef struct { int pid; char comm[64]; int stat; } eb_proc_t;

static int eb_identity_match_score(const eb_copy_t *c, const char *comm) {
  if (!c->identity[0] || !comm[0]) return 0;
  int score = (c->badge == EB_BADGE_VERIFIED) ? 100
            : (c->badge == EB_BADGE_STRINGS)  ? 10 : 0;
  if (!score) return 0;
  size_t clen = strlen(comm), ilen = strlen(c->identity);
  if (!strcasecmp(comm, c->identity)) return score + 50 + (int)ilen;
  if (eb_buf_contains_ci((const unsigned char *)comm, clen, c->identity))
    return score + 25 + (int)ilen;
  if (clen >= 4 && eb_buf_contains_ci((const unsigned char *)c->identity,
                                      ilen, comm))
    return score + 15 + (int)clen;
  /* Prefix key ("kstuff" from "kstuff-ng-p2k"): weakest match. */
  char key[64];
  strncpy(key, c->identity, sizeof key - 1); key[sizeof key - 1] = 0;
  for (char *p = key; *p; p++) if (*p == '-' || *p == ' ') *p = 0;
  if (strlen(key) >= 4 &&
      eb_buf_contains_ci((const unsigned char *)comm, clen, key))
    return score + (int)strlen(key);
  return 0;
}

/* Fills pid_out[g] (0 = not running) for ng groups. */
static void eb_attribute_running(const eb_copy_t *copies,
                                 const eb_group_t *groups, int ng,
                                 const eb_proc_t *procs, int np,
                                 int *pid_out) {
  typedef struct { int group, pid, score; } cand_t;
  static cand_t cands[EB_MAX_GROUPS * 8];
  int nc = 0;
  for (int g = 0; g < ng; g++) pid_out[g] = 0;
  for (int g = 0; g < ng; g++) {
    for (int i = 0; i < np && nc < (int)(sizeof cands / sizeof cands[0]); i++) {
      if (procs[i].stat == EB_PROC_ZOMBIE) continue;  /* dead ≠ running */
      int best = 0;
      for (int k = 0; k < groups[g].ncopies; k++) {
        int s = eb_identity_match_score(&copies[groups[g].copies[k]],
                                        procs[i].comm);
        if (s > best) best = s;
      }
      if (best) {
        cands[nc].group = g; cands[nc].pid = procs[i].pid;
        cands[nc].score = best; nc++;
      }
    }
  }
  /* Best score first (insertion sort; candidate count is small). */
  for (int i = 1; i < nc; i++) {
    cand_t t = cands[i]; int j = i - 1;
    while (j >= 0 && cands[j].score < t.score) { cands[j + 1] = cands[j]; j--; }
    cands[j + 1] = t;
  }
  for (int i = 0; i < nc; i++) {
    if (pid_out[cands[i].group]) continue;      /* group already has a pid */
    int claimed = 0;
    for (int g = 0; g < ng; g++)
      if (pid_out[g] == cands[i].pid) { claimed = 1; break; }
    if (!claimed) pid_out[cands[i].group] = cands[i].pid;
  }
}

/* Detection honesty helpers. */
static int __attribute__((unused)) eb_group_is_hen(const eb_copy_t *copies, const eb_group_t *g) {
  for (int k = 0; k < g->ncopies; k++)
    if (!strcasecmp(copies[g->copies[k]].identity, "AniketosHEN")) return 1;
  return 0;
}
static int __attribute__((unused)) eb_group_is_bootstrapper(const eb_copy_t *copies,
                                    const eb_group_t *g) {
  for (int k = 0; k < g->ncopies; k++)
    if (!strcasecmp(copies[g->copies[k]].identity, "bootstrapper")) return 1;
  return 0;
}
/* Detected pldmgr pid (its own card), 0 if not detected. */
static int __attribute__((unused)) eb_pldmgr_pid(const eb_copy_t *copies, const eb_group_t *groups,
                         int ng, const int *group_pid) {
  for (int g = 0; g < ng; g++)
    for (int k = 0; k < groups[g].ncopies; k++)
      if (!strcasecmp(copies[groups[g].copies[k]].identity, "pldmgr") &&
          group_pid[g])
        return group_pid[g];
  return 0;
}
static void __attribute__((unused)) eb_hen_refusal_message(int pldmgr_pid, char *out, size_t cap) {
  if (pldmgr_pid)
    snprintf(out, cap,
             "Elf Bucket cannot directly detect the AniketosHEN core; "
             "pldmgr is running (pid %d), which indicates the "
             "HEN/Toolbox is up, so it will not run it again.",
             pldmgr_pid);
  else
    snprintf(out, cap,
             "Elf Bucket cannot directly detect the AniketosHEN core, "
             "so it will not run it from here. Start it from Payload "
             "Manager or the Toolbox instead.");
}

/* ---- phase 2: start/stop decisions (pure logic, host-tested) ----
   Anti-double is the heart: a sibling click while the group runs is
   a calm informative answer, never an error and never a second send.
   Locked groups are core only (kstuff, AniketosHEN, bootstrapper,
   elfldr): never started or stopped by Elf Bucket — no
   fake button, and the server refuses to send even if asked.
   Re-running a kernel/game-attached payload that is already loaded
   (possibly invisibly, like the HEN core) can kernel-panic; those
   belong to the Payload Manager / Toolbox sequence, not the bucket.
   OpenLeonidaMenu unlocked by user decision 1 Jan 2027: the user
   starts/stops it manually now, so the bucket must not lock it;
   Start/Stop like ViceTuner, with a card caution. Nothing outside
   core is locked.
   ViceTuner is the user's exception (31 Dec): a stoppable daemon —
   people stop it after playing, not mid-game — with a card caution
   that stopping it while a game runs can crash that game. Start is
   allowed when it is not running; anti-double covers the rest.
   Bootstrapper is one-shot: by the time Elf Bucket can run, it has
   already done its job. Daemons (ftpsrv, ShadowMountPlus, ...) are
   the start/stop citizens. */

/* Stable copy id: FNV-1a 64 over source+path, hex. The UI sends this
   back on POST; the server re-scans and re-decides from scratch, so
   a stale/forged id can at worst name a real scanned copy. */
static void eb_copy_id(const eb_copy_t *c, char out[17]) {
  uint64_t h = 1469598103934665603ULL;
  const unsigned char *p;
  h ^= (uint64_t)(c->source + 1); h *= 1099511628211ULL;
  for (p = (const unsigned char *)c->path; *p; p++) {
    h ^= *p; h *= 1099511628211ULL;
  }
  static const char hexd[] = "0123456789abcdef";
  for (int i = 15; i >= 0; i--) { out[i] = hexd[h & 15]; h >>= 4; }
  out[16] = 0;
}

static int eb_group_index_of(const eb_group_t *groups, int ng, int copy_idx) {
  for (int g = 0; g < ng; g++)
    for (int k = 0; k < groups[g].ncopies; k++)
      if (groups[g].copies[k] == copy_idx) return g;
  return -1;
}
static int eb_group_locked(const eb_copy_t *copies, const eb_group_t *g) {
  for (int k = 0; k < g->ncopies; k++)
    if (copies[g->copies[k]].locked) return 1;
  return 0;
}
static int eb_group_stoppable(const eb_copy_t *copies, const eb_group_t *g) {
  if (eb_group_locked(copies, g)) return 0;
  for (int k = 0; k < g->ncopies; k++)
    if (copies[g->copies[k]].stoppable) return 1;
  return 0;
}

typedef enum { EB_START_OK, EB_START_ALREADY, EB_START_PENDING,
               EB_START_GHOST, EB_START_LOCKED,
               EB_START_ONE_SHOT } eb_start_decision_t;
static int eb_is_one_shot(const eb_copy_t *c) {
  return !strcasecmp(c->identity, "bootstrapper");
}
/* pending_age_sec: seconds since Elf Bucket itself started a copy of
   this group without yet seeing its pid (-1 = none). Rapid double
   clicks land here instead of double-sending to elfldr. */
static eb_start_decision_t eb_decide_start(const eb_copy_t *copies,
                                           const eb_group_t *groups, int ng,
                                           const int *group_pid,
                                           int copy_idx,
                                           long pending_age_sec) {
  if (copies[copy_idx].ghost) return EB_START_GHOST;
  int g = eb_group_index_of(groups, ng, copy_idx);
  if (g >= 0 && group_pid[g]) return EB_START_ALREADY;
  if (eb_is_one_shot(&copies[copy_idx])) return EB_START_ONE_SHOT;
  /* Core ELFs are hidden from the bucket, but a Start naming one
     (stale/forged copy_id) is still refused here, never sent. */
  if (eb_is_core_copy(&copies[copy_idx])) return EB_START_LOCKED;
  if (g >= 0 && eb_group_locked(copies, &groups[g]))
    return EB_START_LOCKED;
  if (copies[copy_idx].locked) return EB_START_LOCKED;
  if (pending_age_sec >= 0 && pending_age_sec < 60)
    return EB_START_PENDING;
  return EB_START_OK;
}

typedef enum { EB_STOP_OK, EB_STOP_NOT_RUNNING, EB_STOP_LOCKED,
               EB_STOP_NOT_DAEMON } eb_stop_decision_t;
static eb_stop_decision_t eb_decide_stop(const eb_copy_t *copies,
                                         const eb_group_t *g, int pid) {
  if (!pid) return EB_STOP_NOT_RUNNING;
  if (eb_group_is_core(copies, g)) return EB_STOP_LOCKED;
  if (eb_group_locked(copies, g)) return EB_STOP_LOCKED;
  if (!eb_group_stoppable(copies, g)) return EB_STOP_NOT_DAEMON;
  return EB_STOP_OK;
}

/* The calm anti-double sentence (user wording, locked). source is
   the door Elf Bucket itself started it from, or NULL when the
   running copy's source is honestly not certain. */
static void eb_already_message(const char *source, char *out, size_t cap) {
  if (source && source[0])
    snprintf(out, cap,
             "No need to run it again — already running from %s.", source);
  else
    snprintf(out, cap,
             "No need to run it again — already running; which sibling "
             "copy it came from is not certain.");
}

/* POST token: 6 digits shown in the console notification at startup.
   Constant-time-ish compare; empty never matches. */
static int eb_token_ok(const char *expected, const char *given) {
  if (!expected || !expected[0] || !given) return 0;
  size_t n = strlen(expected);
  if (strlen(given) != n) return 0;
  unsigned diff = 0;
  for (size_t i = 0; i < n; i++)
    diff |= (unsigned)(expected[i] ^ given[i]);
  return diff == 0;
}

/* TV-browser door: POSTs from the console's own browser arrive from
   loopback. Waiving the token there is safe only with CSRF guards:
   a custom header (forces CORS preflight cross-origin, which we never
   answer), a Host of exactly our loopback address (DNS-rebinding
   sends the attacker's Host), and an Origin, when present, of exactly
   our own page. LAN clients never qualify; they still need the token.
   Other payloads on the console could fake all this, but payloads are
   already fully privileged code — the token guards the LAN, not them. */
static int eb_local_post_ok(int peer_is_loopback, const char *host,
                            const char *origin, const char *local_hdr) {
  if (!peer_is_loopback) return 0;
  if (!local_hdr || strcmp(local_hdr, "1")) return 0;
  if (!host || (strcmp(host, "127.0.0.1:8717") &&
                strcmp(host, "127.0.0.1"))) return 0;
  if (origin && origin[0] && strcmp(origin, "http://127.0.0.1:8717"))
    return 0;
  return 1;
}

/* Minimal JSON string-field extractor for POST bodies like
   {"copy_id":"abc..."}. Bounded, no allocation. Returns 1 on hit. */
static int eb_json_get_string(const char *body, const char *key,
                              char *out, size_t cap) {
  if (!body || !key || cap < 2) return 0;
  char pat[64];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  const char *p = strstr(body, pat);
  if (!p) return 0;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t' || *p == ':') p++;
  if (*p != '"') return 0;
  p++;
  size_t n = 0;
  while (*p && *p != '"' && n + 1 < cap) {
    if (*p == '\\' && p[1]) p++;
    out[n++] = *p++;
  }
  out[n] = 0;
  return *p == '"';
}

/* Header value extractor (case-insensitive name), trims spaces/CR. */
static int eb_header_get(const char *req, const char *name,
                         char *out, size_t cap) {
  if (!req || !name || cap < 2) return 0;
  size_t nlen = strlen(name);
  for (const char *p = req; *p; p++) {
    if (p != req && p[-1] != '\n') continue;
    size_t i = 0;
    while (i < nlen && p[i] &&
           tolower((unsigned char)p[i]) == tolower((unsigned char)name[i]))
      i++;
    if (i != nlen || p[i] != ':') continue;
    p += i + 1;
    while (*p == ' ' || *p == '\t') p++;
    size_t n = 0;
    while (*p && *p != '\r' && *p != '\n' && n + 1 < cap) out[n++] = *p++;
    while (n && (out[n - 1] == ' ' || out[n - 1] == '\t')) n--;
    out[n] = 0;
    return 1;
  }
  return 0;
}

static int eb_is_elf_magic(const unsigned char *buf, size_t len) {
  return len >= 4 && buf[0] == 0x7f && buf[1] == 'E' &&
         buf[2] == 'L' && buf[3] == 'F';
}

__attribute__((unused)) static const char *eb_source_name(eb_source_t s) {
  switch (s) {
    case EB_SRC_PLDMGR: return "Payload Manager";
    case EB_SRC_HEN:    return "AniketosHEN";
    case EB_SRC_HDD:    return "HDD";
    default:            return "Manual inject";
  }
}
__attribute__((unused)) static const char *eb_badge_name(eb_badge_t b) {
  switch (b) {
    case EB_BADGE_VERIFIED:    return "SHA-256 verified";
    case EB_BADGE_STRINGS:     return "Detected from binary strings (guess)";
    case EB_BADGE_IDENTIFYING: return "Identifying...";
    default:                   return "Version unknown";
  }
}
#endif
