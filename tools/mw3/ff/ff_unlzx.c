/* MW3 (Xbox 360, IW5) fastfile -> zone. MW3's DB loader decompresses with XMemDecompressStream (LZX, window 0x80000:
 * sub_821ABB50 creates the context with XMemCreateDecompressionContext(1, {0, 0x80000, 0}, 1)), not zlib as MW2.
 *
 * Layout: "IWff0100", version 0x70, ..., entry count at 0x19, 12-byte entries, two sizes; then "IWffs100" and a signed
 * stream: an 8 KB header, then 8 KB of hashes before every 2 MB of data. The data is a sequence of LZX frames, each a
 * big-endian u16 compressed size (or 0xFF, u16 uncompressed size, u16 compressed size for a short frame), 32 KB each.
 *
 * usage: ff_unlzx <in.ff> <out.zone>     Build: tools/mw3/ff/build.sh (lzxd_xbox.c: libmspack's lzxd without the CAB
 * pad byte after odd-sized uncompressed blocks, which the Xbox 360 variant does not write).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mspack.h"
#include "lzx.h"

struct mem_file { uint8_t* buf; size_t size, off; };

static int m_read(struct mspack_file* f, void* b, int n) {
  struct mem_file* m = (struct mem_file*)f;
  size_t left = m->size - m->off, take = (size_t)n < left ? (size_t)n : left;
  memcpy(b, m->buf + m->off, take); m->off += take; return (int)take;
}
static int m_write(struct mspack_file* f, void* b, int n) {
  struct mem_file* m = (struct mem_file*)f;
  if (m->off + n > m->size) { size_t ns = (m->off + n) * 2; m->buf = realloc(m->buf, ns); m->size = ns; }
  memcpy(m->buf + m->off, b, n); m->off += n; return n;
}
static void* m_alloc(struct mspack_system* s, size_t n) { (void)s; return calloc(n, 1); }
static void m_free(void* p) { free(p); }
static void m_copy(void* s, void* d, size_t n) { memcpy(d, s, n); }

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

int main(int argc, char** argv) {
  if (argc != 3) { fprintf(stderr, "usage: ff_unlzx <in.ff> <out.zone>\n"); return 2; }
  FILE* f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t* d = malloc(len); if (fread(d, 1, len, f) != (size_t)len) { perror("read"); return 1; } fclose(f);
  if (memcmp(d, "IWff0100", 8) && memcmp(d, "IWffu100", 8)) { fprintf(stderr, "%s: not a 360 fastfile\n", argv[1]); return 1; }
  size_t body = 0x1D + (size_t)be32(d + 0x19) * 12 + 8;
  /* The data stream with the signed layout's hash blocks taken out. */
  uint8_t* s = malloc(len); size_t sl = 0;
  if (!memcmp(d + body, "IWffs100", 8)) {
    size_t at = body + 0x2000;
    while (at + 0x2000 < (size_t)len) {
      at += 0x2000;
      size_t n = (size_t)len - at < 0x200000 ? (size_t)len - at : 0x200000;
      memcpy(s + sl, d + at, n); sl += n; at += n;
    }
  } else {
    memcpy(s, d + body, len - body); sl = len - body;
  }
  /* Frames: their offsets in the compressed bit stream and their uncompressed sizes. */
  size_t nf = 0, cap = 1024; size_t *foff = malloc(cap * sizeof(size_t)), *fus = malloc(cap * sizeof(size_t));
  uint8_t* c = malloc(sl); size_t cl = 0, out_len = 0, p = 0;
  while (p + 2 <= sl) {
    size_t us = 0x8000, cs;
    if (s[p] == 0xFF) { us = s[p + 1] << 8 | s[p + 2]; cs = s[p + 3] << 8 | s[p + 4]; p += 5; }
    else { cs = s[p] << 8 | s[p + 1]; p += 2; }
    if (cs == 0 || p + cs > sl) break;
    if (nf == cap) { cap *= 2; foff = realloc(foff, cap * sizeof(size_t)); fus = realloc(fus, cap * sizeof(size_t)); }
    foff[nf] = cl; fus[nf] = us; nf++;
    memcpy(c + cl, s + p, cs); cl += cs; p += cs; out_len += us;
  }
  struct mspack_system sys = { 0 };
  sys.read = m_read; sys.write = m_write; sys.alloc = m_alloc; sys.free = m_free; sys.copy = m_copy;
  struct mem_file out = { malloc(out_len + 1), out_len + 1, 0 };
  /* The compressor restarts its LZX stream now and then (a fresh header and trees in the middle of a map's zone:
   * mp_seatown at frame 2784). Decode one stream until it fails, then start a new one at the frame it failed in. */
  size_t first = 0; int streams = 0;
  while (first < nf) {
    size_t seg_out = 0; for (size_t i = first; i < nf; i++) seg_out += fus[i];
    struct mem_file in = { c + foff[first], cl - foff[first], 0 };
    size_t before = out.off;
    struct lzxd_stream* z = lzxd_init(&sys, (struct mspack_file*)&in, (struct mspack_file*)&out, 19, 0, 0x8000,
                                      (off_t)seg_out, 0);
    if (!z) { fprintf(stderr, "lzxd_init failed\n"); return 1; }
    int rc = lzxd_decompress(z, (off_t)seg_out);
    lzxd_free(z);
    streams++;
    if (rc == MSPACK_ERR_OK) break;
    size_t done = (out.off - before) / 0x8000; /* whole frames written by this stream */
    if (done == 0) { fprintf(stderr, "%s: LZX error %d at frame %zu\n", argv[1], rc, first); return 1; }
    out.off = before + done * 0x8000;
    first += done;
  }
  FILE* o = fopen(argv[2], "wb"); fwrite(out.buf, 1, out.off, o); fclose(o);
  printf("%s: %zu frames, %d LZX stream(s) -> %zu bytes\n", argv[1], nf, streams, out.off);
  return 0;
}
