/* Host-side unit tests: grouping + identification + SHA-256. */
#include <stdio.h>
#include <assert.h>
#include "../src/core.h"
#include "../src/sha256.h"

static eb_copy_t mk(const char *file, eb_source_t src, const char *hash,
                    const char *sample) {
  eb_copy_t c; memset(&c, 0, sizeof c);
  snprintf(c.path, sizeof c.path, "/x/%s", file);
  strncpy(c.filename, file, sizeof c.filename - 1);
  c.source = src;
  if (hash) strncpy(c.sha256, hash, sizeof c.sha256 - 1);
  eb_identify(&c, (const unsigned char *)sample, sample ? strlen(sample) : 0);
  return c;
}
#define FTP "284783dbf014235c44904ed83a2900398576191ce49dc2ccdc258d802a35a673"
#define ORB60 "37fd4bb57816d7e92665aa9bf0c67a6639012332be44b05c4810e4ae4b54ee07"
#define ORB29 "501549580beb71e1dd3aa888d1a85b5e7cff5ac752e564b1ea9b1cdf70ebfbec"
#define KST "1d159290460f1701d7f35a5871ed5e28db05f7d7f0705471a773aa7a2da05a3d"
#define KST_OLD "86ef057dfb1bbd787b0c8e8e9d388bb48a9a5ed6f142172c64031a5ba8cdd0d5"
#define HASH_X "2222222222222222222222222222222222222222222222222222222222222222"
#define HASH_Y "3333333333333333333333333333333333333333333333333333333333333333"
#define HASH_Z "4444444444444444444444444444444444444444444444444444444444444444"

int main(void) {
  /* SHA-256 known vectors */
  eb_sha256_t s; char out[65];
  eb_sha256_init(&s); eb_sha256_final(&s, out);
  assert(!strcmp(out, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  eb_sha256_init(&s); eb_sha256_update(&s, (unsigned char*)"abc", 3);
  eb_sha256_final(&s, out);
  assert(!strcmp(out, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  /* streaming across block boundary */
  eb_sha256_init(&s);
  for (int i = 0; i < 1000; i++) eb_sha256_update(&s, (unsigned char*)"a", 1);
  eb_sha256_final(&s, out);
  assert(!strcmp(out, "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3"));

  eb_copy_t copies[8]; int n = 0;
  copies[n++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  copies[n++] = mk("ftpsrv-drakmor.elf", EB_SRC_HEN, FTP, NULL);   /* identical sibling */
  copies[n++] = mk("orbit-store.elf", EB_SRC_HEN, ORB60, NULL);
  copies[n++] = mk("orbit_store-29MB-backup.elf", EB_SRC_HDD, ORB29, NULL); /* spread */
  copies[n++] = mk("kstuff-ng-p2k-1.06.3.elf", EB_SRC_PLDMGR, KST, NULL);
  copies[n++] = mk("renamed-thing.elf", EB_SRC_HDD, FTP, NULL);    /* rename-proof */
  copies[n++] = mk("mystery.elf", EB_SRC_HEN,
                   "0000000000000000000000000000000000000000000000000000000000000000",
                   "hello nanoDNS world");                          /* strings guess */
  copies[n++] = mk("unknown.elf", EB_SRC_HDD,
                   "1111111111111111111111111111111111111111111111111111111111111111",
                   "nothing known here");                           /* unknown solo */

  assert(copies[0].badge == EB_BADGE_VERIFIED);
  assert(!strcmp(copies[0].version, "1.16.2-ng"));
  assert(copies[4].locked == 1);
  assert(copies[6].badge == EB_BADGE_STRINGS);
  assert(copies[7].badge == EB_BADGE_UNKNOWN);

  /* badge spoofing: one flipped hash digit must drop verified */
  eb_copy_t spoof = mk("ftpsrv.elf", EB_SRC_HEN,
    "284783dbf014235c44904ed83a2900398576191ce49dc2ccdc258d802a35a674", NULL);
  assert(spoof.badge != EB_BADGE_VERIFIED);

  eb_group_t groups[EB_MAX_GROUPS];
  int ng = eb_group_copies(copies, n, groups);
  printf("groups=%d\n", ng);
  for (int g = 0; g < ng; g++)
    printf("  %s copies=%d spread=%d guessed=%d\n", groups[g].name,
           groups[g].ncopies, groups[g].version_spread, groups[g].guessed_grouping);
  assert(ng == 5);                       /* ftpsrv, orbit, kstuff, nanoDNS, unknown */
  int ftp_group = -1, orb_group = -1;
  for (int g = 0; g < ng; g++) {
    if (!strcmp(groups[g].name, "ftpsrv")) ftp_group = g;
    if (!strcmp(groups[g].name, "orbit-store")) orb_group = g;
  }
  assert(ftp_group >= 0 && groups[ftp_group].ncopies == 3);
  assert(groups[ftp_group].version_spread == 0);
  assert(orb_group >= 0 && groups[orb_group].ncopies == 2);
  assert(groups[orb_group].version_spread == 1);

  /* ---- live-UI false positives, 31 Dec ---- */
  /* Launchers mention other payloads; self-name must win. */
  eb_copy_t hen = mk("AniketosHEN.elf", EB_SRC_PLDMGR, HASH_X,
                     "loading kstuff ... AniketosHEN toolbox pldmgr");
  assert(hen.badge == EB_BADGE_STRINGS);
  assert(!strcmp(hen.identity, "AniketosHEN"));
  eb_copy_t pld = mk("pldmgr.elf", EB_SRC_HEN, HASH_Y,
                     "kstuff not loaded; pldmgr web ui");
  assert(!strcmp(pld.identity, "pldmgr"));
  eb_copy_t bfp = mk("bfpilot.elf", EB_SRC_HEN, HASH_Z,
                     "connect via ftpsrv; bfpilot ready");
  assert(!strcmp(bfp.identity, "bfpilot"));

  /* A strings guess never joins a SHA-verified family. */
  eb_copy_t mix[3]; int mn = 0;
  mix[mn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  mix[mn++] = mk("ftpsrv-maybe.elf", EB_SRC_HDD, HASH_X, "ftpsrv here");
  mix[mn++] = mk("kstuff-maybe.elf", EB_SRC_HDD, HASH_Y, "kstuff here");
  assert(mix[1].badge == EB_BADGE_STRINGS);
  eb_group_t mg[EB_MAX_GROUPS];
  int mng = eb_group_copies(mix, mn, mg);
  assert(mng == 3);            /* verified ftpsrv stands alone */

  /* kstuff-ng + kstuff-ng-p2k: one family, version spread. */
  eb_copy_t ks[2];
  ks[0] = mk("kstuff-ng-p2k-1.06.3.elf", EB_SRC_PLDMGR, KST, NULL);
  ks[1] = mk("kstuff-ng-14.00-notf-fpkgp2-p3.elf", EB_SRC_PLDMGR,
             KST_OLD, NULL);
  eb_group_t kg[EB_MAX_GROUPS];
  int kng = eb_group_copies(ks, 2, kg);
  assert(kng == 1);
  assert(!strcmp(kg[0].name, "kstuff-ng"));
  assert(kg[0].ncopies == 2 && kg[0].version_spread == 1);

  /* Unknown card title drops ".elf". */
  eb_copy_t unk = mk("cheatrunner.elf", EB_SRC_HEN, HASH_Z, "???");
  eb_group_t ug[EB_MAX_GROUPS];
  assert(eb_group_copies(&unk, 1, ug) == 1);
  assert(!strcmp(ug[0].name, "cheatrunner"));

  /* Running attribution: pid 84 claimed once, by the verified
     kstuff-ng family — not by a guessed "kstuff" lookalike. */
  eb_copy_t rc[4]; int rn = 0;
  rc[rn++] = mk("kstuff-ng-p2k-1.06.3.elf", EB_SRC_PLDMGR, KST, NULL);
  rc[rn++] = mk("kstuff-ng-14.00.elf", EB_SRC_PLDMGR, KST_OLD, NULL);
  rc[rn++] = mk("kstuff-maybe.elf", EB_SRC_HDD, HASH_X, "kstuff here");
  rc[rn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  eb_group_t rg[EB_MAX_GROUPS];
  int rng = eb_group_copies(rc, rn, rg);
  assert(rng == 3);
  eb_proc_t procs[3] = {{84, "kstuff"}, {85, "ftpsrv"}, {192, "payload.elf"}};
  int pids[EB_MAX_GROUPS];
  eb_attribute_running(rc, rg, rng, procs, 3, pids);
  int claims84 = 0;
  for (int g = 0; g < rng; g++) {
    if (pids[g] == 84) {
      claims84++;
      assert(!strcmp(rg[g].name, "kstuff-ng"));
      assert(!rg[g].guessed_grouping);
    }
    if (!strcmp(rg[g].name, "ftpsrv")) assert(pids[g] == 85);
  }
  assert(claims84 == 1);

  /* ---- phase 2: start/stop decisions ---- */
  /* Copies: ftpsrv x2 (stoppable), kstuff p2k (locked), ViceTuner
     (stoppable daemon, user 31 Dec), AniketosHEN guess (locked),
     bootstrapper (one-shot),
     ghost entry. */
  eb_copy_t pc[7]; int pn = 0;
  pc[pn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  pc[pn++] = mk("ftpsrv-drakmor.elf", EB_SRC_HEN, FTP, NULL);
  pc[pn++] = mk("kstuff-ng-p2k-1.06.3.elf", EB_SRC_PLDMGR, KST, NULL);
  pc[pn++] = mk("ViceTuner_v2.4.4.elf", EB_SRC_PLDMGR,
                "ec3637ce619dadb31b15e117c5bb8e8ac5e974dfebf4fa6d5f79ea151549447c",
                NULL);
  pc[pn++] = mk("AniketosHEN.elf", EB_SRC_PLDMGR, HASH_X,
                "AniketosHEN toolbox");
  pc[pn++] = mk("bootstrapper.elf", EB_SRC_PLDMGR,
                "9649e776996b52f683e9529be6c2aadd2813a4659d31de5ad98b6b33867604ea",
                NULL);
  pc[pn] = mk("ghost.elf", EB_SRC_PLDMGR, NULL, NULL);
  pc[pn].ghost = 1; pn++;
  eb_group_t pg[EB_MAX_GROUPS];
  int png = eb_group_copies(pc, pn, pg);
  int ftp_g = eb_group_index_of(pg, png, 0);
  int kst_g = eb_group_index_of(pg, png, 2);
  int vice_g = eb_group_index_of(pg, png, 3);
  int hen_g = eb_group_index_of(pg, png, 4);
  int boot_g = eb_group_index_of(pg, png, 5);
  assert(ftp_g >= 0 && pg[ftp_g].ncopies == 2);
  assert(eb_group_stoppable(pc, &pg[ftp_g]));
  assert(eb_group_locked(pc, &pg[kst_g]));
  assert(!eb_group_locked(pc, &pg[vice_g]));
  assert(eb_group_stoppable(pc, &pg[vice_g]));
  assert(eb_group_locked(pc, &pg[hen_g]));
  assert(eb_group_locked(pc, &pg[boot_g]));
  assert(!eb_group_stoppable(pc, &pg[boot_g]));

  int ppids[EB_MAX_GROUPS] = {0};
  /* Not running: start ok, stop says not running. */
  assert(eb_decide_start(pc, pg, png, ppids, 0, -1) == EB_START_OK);
  assert(eb_decide_stop(pc, &pg[ftp_g], 0) == EB_STOP_NOT_RUNNING);
  /* Sibling running: anti-double for BOTH copies, calm message. */
  ppids[ftp_g] = 85;
  assert(eb_decide_start(pc, pg, png, ppids, 0, -1) == EB_START_ALREADY);
  assert(eb_decide_start(pc, pg, png, ppids, 1, -1) == EB_START_ALREADY);
  char msg[256];
  eb_already_message("Payload Manager", msg, sizeof msg);
  assert(!strcmp(msg, "No need to run it again — already running "
                      "from Payload Manager."));
  eb_already_message(NULL, msg, sizeof msg);
  assert(strstr(msg, "not certain"));
  /* Daemon stop ok; locked stop refused even with a pid. */
  assert(eb_decide_stop(pc, &pg[ftp_g], 85) == EB_STOP_OK);
  ppids[kst_g] = 84;
  assert(eb_decide_stop(pc, &pg[kst_g], 84) == EB_STOP_LOCKED);
  assert(eb_decide_start(pc, pg, png, ppids, 2, -1) == EB_START_ALREADY);
  /* ViceTuner: stop ok with attributed pid; start ok when not
     running, anti-double when running. */
  assert(eb_decide_stop(pc, &pg[vice_g], 94) == EB_STOP_OK);
  assert(eb_decide_stop(pc, &pg[vice_g], 0) == EB_STOP_NOT_RUNNING);
  ppids[vice_g] = 94;
  assert(eb_decide_start(pc, pg, png, ppids, 3, -1) == EB_START_ALREADY);
  ppids[vice_g] = 0;
  assert(eb_decide_stop(pc, &pg[hen_g], 82) == EB_STOP_LOCKED);
  assert(eb_decide_stop(pc, &pg[boot_g], 90) == EB_STOP_LOCKED);
  /* Dangerous re-starts refused by the server decision itself,
     even when no pid is attributed (invisible core / one-shot). */
  int zpids[EB_MAX_GROUPS] = {0};
  assert(eb_decide_start(pc, pg, png, zpids, 2, -1) == EB_START_LOCKED);
  assert(eb_decide_start(pc, pg, png, zpids, 3, -1) == EB_START_OK);
  assert(eb_decide_start(pc, pg, png, zpids, 4, -1) == EB_START_LOCKED);
  assert(eb_decide_start(pc, pg, png, zpids, 5, -1) == EB_START_ONE_SHOT);
  assert(eb_decide_start(pc, pg, png, zpids, 0, -1) == EB_START_OK);
  /* Ghost never starts; just-started pending blocks rapid re-click. */
  assert(eb_decide_start(pc, pg, png, ppids, 6, -1) == EB_START_GHOST);
  ppids[ftp_g] = 0;
  assert(eb_decide_start(pc, pg, png, ppids, 1, 5) == EB_START_PENDING);
  assert(eb_decide_start(pc, pg, png, ppids, 1, 120) == EB_START_OK);

  /* Copy ids: stable, path-sensitive, 16 hex chars. */
  char id1[17], id2[17], id3[17];
  eb_copy_id(&pc[0], id1); eb_copy_id(&pc[0], id2);
  eb_copy_id(&pc[1], id3);
  assert(!strcmp(id1, id2) && strcmp(id1, id3) && strlen(id1) == 16);

  /* Token compare. */
  assert(eb_token_ok("123456", "123456"));
  assert(!eb_token_ok("123456", "123457"));
  assert(!eb_token_ok("123456", ""));
  assert(!eb_token_ok("123456", NULL));
  assert(!eb_token_ok("", ""));
  assert(!eb_token_ok("123456", "1234567"));

  /* POST body + header parsing. */
  char jout[64];
  assert(eb_json_get_string("{\"copy_id\":\"abc123\"}", "copy_id",
                            jout, sizeof jout));
  assert(!strcmp(jout, "abc123"));
  assert(eb_json_get_string("{ \"group\" : \"ftpsrv\" }", "group",
                            jout, sizeof jout));
  assert(!strcmp(jout, "ftpsrv"));
  assert(!eb_json_get_string("{}", "copy_id", jout, sizeof jout));
  assert(!eb_json_get_string(NULL, "copy_id", jout, sizeof jout));
  const char *req = "POST /api/start HTTP/1.0\r\n"
                    "Content-Length: 20\r\n"
                    "x-bucket-token: 123456 \r\n\r\n{}";
  assert(eb_header_get(req, "X-Bucket-Token", jout, sizeof jout));
  assert(!strcmp(jout, "123456"));
  assert(eb_header_get(req, "Content-Length", jout, sizeof jout));
  assert(!strcmp(jout, "20"));
  assert(!eb_header_get(req, "X-Nope", jout, sizeof jout));

  /* ELF magic guard before sending to elfldr. */
  unsigned char elf[4] = {0x7f, 'E', 'L', 'F'};
  unsigned char notelf[4] = {'M', 'Z', 0, 0};
  assert(eb_is_elf_magic(elf, 4));
  assert(!eb_is_elf_magic(notelf, 4));
  assert(!eb_is_elf_magic(elf, 3));
  /* TV-browser door: loopback token waiver + CSRF guards. */
  assert(eb_local_post_ok(1, "127.0.0.1:8717",
                          "http://127.0.0.1:8717", "1"));
  assert(eb_local_post_ok(1, "127.0.0.1", NULL, "1"));
  assert(eb_local_post_ok(1, "127.0.0.1:8717", "", "1"));
  assert(!eb_local_post_ok(0, "127.0.0.1:8717",
                           "http://127.0.0.1:8717", "1")); /* LAN */
  assert(!eb_local_post_ok(1, "evil.example:8717",
                           "http://127.0.0.1:8717", "1")); /* rebind */
  assert(!eb_local_post_ok(1, "127.0.0.1:8717",
                           "http://evil.example", "1"));   /* CSRF */
  assert(!eb_local_post_ok(1, "127.0.0.1:8717",
                           "http://127.0.0.1:8717", NULL));
  assert(!eb_local_post_ok(1, "127.0.0.1:8717",
                           "http://127.0.0.1:8717", "0"));
  assert(!eb_local_post_ok(1, NULL, NULL, "1"));

  /* ---- self-exclusion (user, 31 Dec) ----
     Elf Bucket does not list itself. Its binary embeds the identity
     DB, so its own copy was guessed "OpenLeonidaMenu" on the live UI;
     the startup-banner needle (longest) now identifies it, and the
     scanner/filter drop exactly itself — nothing else. */
  assert(eb_is_self_copy(
      "/data/pldmgr/payloads/local/elf-bucket/elf-bucket.elf",
      "elf-bucket.elf"));
  assert(eb_is_self_copy("/data/AniketosHEN_2.0/payloads/elf-bucket.elf",
                         "elf-bucket.elf"));
  assert(eb_is_self_copy("/mnt/usb0/Payloads/ELF-BUCKET.ELF",
                         "ELF-BUCKET.ELF"));
  /* Ghost of the elf-bucket slug (meta.json, .elf missing). */
  assert(eb_is_self_copy("/data/pldmgr/payloads/local/elf-bucket",
                         "elf-bucket"));
  /* Lookalikes and other ELFs are NOT excluded. */
  assert(!eb_is_self_copy("/mnt/usb0/Payloads/elf-bucket-backup.elf",
                          "elf-bucket-backup.elf"));
  assert(!eb_is_self_copy("/mnt/usb0/Payloads/my-elf-bucket.elf",
                          "my-elf-bucket.elf"));
  assert(!eb_is_self_copy(
      "/data/pldmgr/payloads/local/elf-bucket2/elf-bucket2.elf",
      "elf-bucket2.elf"));
  assert(!eb_is_self_copy(
      "/data/pldmgr/payloads/local/openleonidamenu/"
      "OpenLeonidaMenu-v0.7.0.elf", "OpenLeonidaMenu-v0.7.0.elf"));
  assert(!eb_is_self_copy("/data/AniketosHEN_2.0/payloads/ftpsrv.elf",
                          "ftpsrv.elf"));
  /* Banner beats the identity-DB mentions inside Elf Bucket itself. */
  eb_copy_t self = mk("renamed-bucket.elf", EB_SRC_HDD, HASH_X,
                      "openleonidamenu ftpsrv kstuff; "
                      "Elf Bucket is on port %d");
  assert(!strcmp(self.identity, "Elf Bucket"));
  /* Filter: self (by path) + renamed self (by identity) drop out;
     real OpenLeonidaMenu, a lookalike backup and ftpsrv stay. */
  eb_copy_t sc[5]; int sn = 0;
  sc[sn] = mk("elf-bucket.elf", EB_SRC_PLDMGR, HASH_X, "whatever");
  snprintf(sc[sn].path, sizeof sc[sn].path,
           "/data/pldmgr/payloads/local/elf-bucket/elf-bucket.elf");
  sn++;
  sc[sn++] = self;
  sc[sn++] = mk("OpenLeonidaMenu-v0.7.0.elf", EB_SRC_HDD,
                "71c1aca9216b83a59f5c8c79890900c29808686980c0692ceb556b692f7ecc79",
                NULL);
  sc[sn++] = mk("elf-bucket-backup.elf", EB_SRC_HDD, HASH_Y,
                "nothing known here");
  sc[sn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  sn = eb_filter_self(sc, sn);
  assert(sn == 3);
  eb_group_t sg[EB_MAX_GROUPS];
  int sng = eb_group_copies(sc, sn, sg);
  assert(sng == 3);
  int saw_leo = 0, saw_backup = 0, saw_ftp = 0;
  for (int g = 0; g < sng; g++) {
    assert(strcmp(sg[g].name, "Elf Bucket"));
    if (!strcmp(sg[g].name, "OpenLeonidaMenu")) saw_leo = 1;
    if (!strcmp(sg[g].name, "elf-bucket-backup")) saw_backup = 1;
    if (!strcmp(sg[g].name, "ftpsrv")) saw_ftp = 1;
  }
  assert(saw_leo && saw_backup && saw_ftp);

  /* ---- AniketosHEN honesty (user correction, 31 Dec) ----
     HEN core is NOT directly detected: never claim it RUNNING.
     pldmgr is its own detected card; HEN Start still refused. */
  eb_copy_t hc[3]; int hn = 0;
  hc[hn++] = mk("AniketosHEN.elf", EB_SRC_PLDMGR, HASH_X,
                "AniketosHEN toolbox kstuff");
  hc[hn++] = mk("pldmgr.elf", EB_SRC_HEN, HASH_Y, "pldmgr web ui kstuff");
  hc[hn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  eb_group_t hg[EB_MAX_GROUPS];
  int hng = eb_group_copies(hc, hn, hg);
  assert(hng == 3);
  int hen_card = eb_group_index_of(hg, hng, 0);
  int pld_card = eb_group_index_of(hg, hng, 1);
  assert(hen_card != pld_card);
  assert(!strcmp(hg[hen_card].name, "AniketosHEN"));
  assert(!strcmp(hg[pld_card].name, "pldmgr"));
  assert(eb_group_is_hen(hc, &hg[hen_card]));
  eb_proc_t hprocs[2] = {{82, "pldmgr"}, {85, "ftpsrv"}};
  int hpids[EB_MAX_GROUPS];
  eb_attribute_running(hc, hg, hng, hprocs, 2, hpids);
  assert(hpids[hen_card] == 0);          /* not detected, honestly */
  assert(hpids[pld_card] == 82);         /* pldmgr detected itself */
  assert(eb_pldmgr_pid(hc, hg, hng, hpids) == 82);
  char hmsg[320];
  eb_hen_refusal_message(82, hmsg, sizeof hmsg);
  assert(strstr(hmsg, "cannot directly detect"));
  assert(strstr(hmsg, "pldmgr is running (pid 82)"));
  assert(eb_decide_start(hc, hg, hng, hpids, 0, -1) == EB_START_LOCKED);
  assert(eb_decide_start(hc, hg, hng, hpids, 1, -1) == EB_START_ALREADY);
  assert(eb_decide_stop(hc, &hg[hen_card], 0) == EB_STOP_NOT_RUNNING);
  int hz[EB_MAX_GROUPS] = {0};
  assert(eb_decide_start(hc, hg, hng, hz, 0, -1) == EB_START_LOCKED);
  assert(eb_decide_start(hc, hg, hng, hz, 1, -1) == EB_START_OK);
  /* Bootstrapper by strings guess is one-shot, not claimed running. */
  eb_copy_t bg = mk("bootstrapper.elf", EB_SRC_HDD, HASH_Z,
                    "bootstrapper ready");
  assert(bg.locked && eb_is_one_shot(&bg));

  /* ---- core category hidden (user idea, 31 Dec) ----
     AniketosHEN, bootstrapper, kstuff family, elfldr/elfloader are
     hidden from the bucket; managed ELFs stay. Hiding is display
     only: Start/Stop for a core copy is still refused. */
#define BOOT "9649e776996b52f683e9529be6c2aadd2813a4659d31de5ad98b6b33867604ea"
#define VTUN "ec3637ce619dadb31b15e117c5bb8e8ac5e974dfebf4fa6d5f79ea151549447c"
#define PSUP "b2d45751a3db4b33ec3ec991a2fd119491cd152613f02bec40027264a54ad7f0"
#define SHAD "ae28a25402ffa3d11edf0de835aab052d2514ac7b1a4b0a50c38ddb853b5986e"
#define LEO  "71c1aca9216b83a59f5c8c79890900c29808686980c0692ceb556b692f7ecc79"
  eb_copy_t cc[16]; int cn = 0;
  int i_hen   = cn; cc[cn++] = mk("AniketosHEN.elf", EB_SRC_PLDMGR, HASH_X,
                                  "AniketosHEN toolbox kstuff");
  int i_boot  = cn; cc[cn++] = mk("bootstrapper.elf", EB_SRC_PLDMGR, BOOT, NULL);
  int i_kst   = cn; cc[cn++] = mk("kstuff-ng-p2k-1.06.3.elf", EB_SRC_PLDMGR, KST, NULL);
  int i_kold  = cn; cc[cn++] = mk("kstuff-ng-14.00.elf", EB_SRC_PLDMGR, KST_OLD, NULL);
  int i_ldr   = cn; cc[cn++] = mk("elfldr.elf", EB_SRC_PLDMGR, HASH_Y,
                                  "nothing known here");
  int i_loader= cn; cc[cn++] = mk("elfloader.elf", EB_SRC_HDD, HASH_Z,
                                  "nothing known here");
  int i_ftp   = cn; cc[cn++] = mk("ftpsrv-ps5.elf", EB_SRC_PLDMGR, FTP, NULL);
  int i_vt    = cn; cc[cn++] = mk("ViceTuner_v2.4.4.elf", EB_SRC_HEN, VTUN, NULL);
  int i_pld   = cn; cc[cn++] = mk("pldmgr.elf", EB_SRC_HEN, "5555555555555555555555555555555555555555555555555555555555555555",
                                  "pldmgr web ui kstuff");
  int i_psup  = cn; cc[cn++] = mk("ps5upload.elf", EB_SRC_PLDMGR, PSUP, NULL);
  int i_shad  = cn; cc[cn++] = mk("shadowmountplus.elf", EB_SRC_HEN, SHAD, NULL);
  int i_orb   = cn; cc[cn++] = mk("orbit-store.elf", EB_SRC_HEN, ORB60, NULL);
  int i_leo   = cn; cc[cn++] = mk("OpenLeonidaMenu.elf", EB_SRC_HDD, LEO, NULL);
  int i_cheat = cn; cc[cn++] = mk("cheatrunner.elf", EB_SRC_HEN, "6666666666666666666666666666666666666666666666666666666666666666",
                                  "nothing known here");
  int i_dns   = cn; cc[cn++] = mk("nanodns.elf", EB_SRC_HEN, "7777777777777777777777777777777777777777777777777777777777777777",
                                  "hello nanoDNS world");
  assert(eb_is_core_copy(&cc[i_hen]) && eb_is_core_copy(&cc[i_boot]));
  assert(eb_is_core_copy(&cc[i_kst]) && eb_is_core_copy(&cc[i_kold]));
  assert(eb_is_core_copy(&cc[i_ldr]) && eb_is_core_copy(&cc[i_loader]));
  assert(!eb_is_core_copy(&cc[i_ftp]) && !eb_is_core_copy(&cc[i_vt]));
  assert(!eb_is_core_copy(&cc[i_pld]) && !eb_is_core_copy(&cc[i_psup]));
  assert(!eb_is_core_copy(&cc[i_shad]) && !eb_is_core_copy(&cc[i_orb]));
  assert(!eb_is_core_copy(&cc[i_leo]) && !eb_is_core_copy(&cc[i_cheat]));
  assert(!eb_is_core_copy(&cc[i_dns]));
  eb_group_t cg[EB_MAX_GROUPS];
  int cng = eb_group_copies(cc, cn, cg);
  int visible = 0;
  for (int g = 0; g < cng; g++) {
    if (eb_group_is_core(cc, &cg[g])) continue;
    visible++;
    assert(strcmp(cg[g].name, "AniketosHEN"));
    assert(strcmp(cg[g].name, "bootstrapper"));
    assert(strcmp(cg[g].name, "kstuff-ng"));
    assert(strcmp(cg[g].name, "elfldr"));
    assert(strcmp(cg[g].name, "elfloader"));
  }
  /* ftpsrv, ViceTuner, pldmgr, PS5Upload, ShadowMountPlus,
     orbit-store, OpenLeonidaMenu, cheatrunner, nanoDNS */
  assert(visible == 9);
  /* Hidden core Start still refused server-side, never sent. */
  int cz[EB_MAX_GROUPS] = {0};
  assert(eb_decide_start(cc, cg, cng, cz, i_hen, -1) == EB_START_LOCKED);
  assert(eb_decide_start(cc, cg, cng, cz, i_boot, -1) == EB_START_ONE_SHOT);
  assert(eb_decide_start(cc, cg, cng, cz, i_kst, -1) == EB_START_LOCKED);
  assert(eb_decide_start(cc, cg, cng, cz, i_ldr, -1) == EB_START_LOCKED);
  assert(eb_decide_start(cc, cg, cng, cz, i_loader, -1) == EB_START_LOCKED);
  assert(eb_decide_start(cc, cg, cng, cz, i_ftp, -1) == EB_START_OK);
  int kst_card = eb_group_index_of(cg, cng, i_kst);
  int cpids[EB_MAX_GROUPS] = {0};
  cpids[kst_card] = 84;
  assert(eb_decide_start(cc, cg, cng, cpids, i_kst, -1) == EB_START_ALREADY);
  assert(eb_decide_stop(cc, &cg[kst_card], 84) == EB_STOP_LOCKED);
  int vt_card = eb_group_index_of(cg, cng, i_vt);
  assert(eb_decide_stop(cc, &cg[vt_card], 94) == EB_STOP_OK);
  /* OpenLeonidaMenu unlocked (user, 1 Jan 2027): manual Start/Stop
     like ViceTuner; nothing outside core is locked. */
  int leo_card = eb_group_index_of(cg, cng, i_leo);
  assert(!cc[i_leo].locked && cc[i_leo].stoppable);
  assert(!eb_group_locked(cc, &cg[leo_card]));
  assert(eb_group_stoppable(cc, &cg[leo_card]));
  assert(eb_decide_start(cc, cg, cng, cz, i_leo, -1) == EB_START_OK);
  assert(eb_decide_stop(cc, &cg[leo_card], 123) == EB_STOP_OK);
  assert(eb_decide_stop(cc, &cg[leo_card], 0) == EB_STOP_NOT_RUNNING);
  for (int g = 0; g < cng; g++)
    if (eb_group_locked(cc, &cg[g])) assert(eb_group_is_core(cc, &cg[g]));

  printf("ALL TESTS PASS\n");
  return 0;
}
