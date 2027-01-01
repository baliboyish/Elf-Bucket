/* SHA-256 (FIPS 180-4), small self-contained implementation for Elf Bucket. */
#ifndef EB_SHA256_H
#define EB_SHA256_H
#include <stdint.h>
#include <string.h>
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t n; } eb_sha256_t;
static const uint32_t EB_K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define EB_RR(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void eb_sha256_block(eb_sha256_t *s, const unsigned char *p) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++)
    w[i] = (uint32_t)p[i*4]<<24 | (uint32_t)p[i*4+1]<<16 | (uint32_t)p[i*4+2]<<8 | p[i*4+3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = EB_RR(w[i-15],7)^EB_RR(w[i-15],18)^(w[i-15]>>3);
    uint32_t s1 = EB_RR(w[i-2],17)^EB_RR(w[i-2],19)^(w[i-2]>>10);
    w[i] = w[i-16]+s0+w[i-7]+s1;
  }
  uint32_t a=s->h[0],b=s->h[1],c=s->h[2],d=s->h[3],e=s->h[4],f=s->h[5],g=s->h[6],h=s->h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t S1 = EB_RR(e,6)^EB_RR(e,11)^EB_RR(e,25);
    uint32_t ch = (e&f)^(~e&g);
    uint32_t t1 = h+S1+ch+EB_K[i]+w[i];
    uint32_t S0 = EB_RR(a,2)^EB_RR(a,13)^EB_RR(a,22);
    uint32_t mj = (a&b)^(a&c)^(b&c);
    uint32_t t2 = S0+mj;
    h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
  }
  s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void eb_sha256_init(eb_sha256_t *s) {
  static const uint32_t h0[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                 0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
  memcpy(s->h, h0, sizeof h0); s->len = 0; s->n = 0;
}
static void eb_sha256_update(eb_sha256_t *s, const unsigned char *p, size_t len) {
  s->len += len;
  while (len) {
    size_t take = 64 - s->n; if (take > len) take = len;
    memcpy(s->buf + s->n, p, take); s->n += take; p += take; len -= take;
    if (s->n == 64) { eb_sha256_block(s, s->buf); s->n = 0; }
  }
}
static void eb_sha256_final(eb_sha256_t *s, char out[65]) {
  uint64_t bits = s->len * 8;
  unsigned char pad = 0x80; eb_sha256_update(s, &pad, 1);
  /* update() counted the pad in len; fix by using saved bits only */
  unsigned char zero = 0;
  while (s->n != 56) eb_sha256_update(s, &zero, 1);
  unsigned char lb[8];
  for (int i = 0; i < 8; i++) lb[i] = (unsigned char)(bits >> (56 - i*8));
  /* feed length without touching s->len bookkeeping further */
  for (int i = 0; i < 8; i++) {
    s->buf[s->n++] = lb[i];
    if (s->n == 64) { eb_sha256_block(s, s->buf); s->n = 0; }
  }
  static const char *hex = "0123456789abcdef";
  for (int i = 0; i < 8; i++)
    for (int j = 0; j < 8; j++)
      out[i*8+j] = hex[(s->h[i] >> (28 - j*4)) & 0xf];
  out[64] = 0;
}
#endif
