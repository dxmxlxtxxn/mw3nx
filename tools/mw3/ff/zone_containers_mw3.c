/* zone_containers_mw3.py in C, for the setup kit (no Python packages on the player's PC): every shader of MW3 (IW5,
 * Xbox 360) zones as the D3D container (0x102A11xx, container[+4] bytes) followed by the physical part (container[+8]
 * bytes), named <ps|vs>_<xxh3_64 of the blob>.bin. The physical part precedes the object, whose container header sits
 * at +40 (pixel) / +872 (vertex); a hit is taken only when the object's leading bytes are all zero.
 *
 * usage: zone_containers_mw3 <out dir> <zone>...      Same output as the Python version, byte for byte.
 */
#define XXH_INLINE_ALL
#include "xxhash.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0755)
#endif

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* Open-addressing set of the hashes written so far. */
static uint64_t* set_keys;
static size_t set_cap, set_n;
static int set_add(uint64_t k) {
  if ((set_n + 1) * 2 > set_cap) {
    size_t ncap = set_cap ? set_cap * 2 : 1 << 16;
    uint64_t* nk = calloc(ncap, 8);
    /* Keys are stored +1 so 0 marks empty (a hash of UINT64_MAX would collide with 0: practically never). */
    for (size_t i = 0; i < set_cap; ++i) {
      if (set_keys[i]) {
        size_t j = (size_t)(set_keys[i] * 0x9E3779B97F4A7C15ull) & (ncap - 1);
        while (nk[j]) j = (j + 1) & (ncap - 1);
        nk[j] = set_keys[i];
      }
    }
    free(set_keys);
    set_keys = nk;
    set_cap = ncap;
  }
  uint64_t v = k + 1;
  size_t j = (size_t)(v * 0x9E3779B97F4A7C15ull) & (set_cap - 1);
  while (set_keys[j]) {
    if (set_keys[j] == v) return 0;
    j = (j + 1) & (set_cap - 1);
  }
  set_keys[j] = v;
  ++set_n;
  return 1;
}

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: zone_containers_mw3 <out dir> <zone>...\n"); return 2; }
  const char* out = argv[1];
  MKDIR(out);
  for (int a = 2; a < argc; ++a) {
    FILE* f = fopen(argv[a], "rb");
    if (!f) { perror(argv[a]); return 1; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* z = malloc(len ? (size_t)len : 1);
    if (fread(z, 1, (size_t)len, f) != (size_t)len) { fprintf(stderr, "%s: read failed\n", argv[a]); return 1; }
    fclose(f);
    size_t n = (size_t)len;
    unsigned found = 0, fresh = 0, bad = 0;
    for (size_t h = 0; h + 4 <= n; ++h) {
      if (z[h] != 0x10 || z[h + 1] != 0x2A || z[h + 2] != 0x11) continue;
      uint8_t kind = z[h + 3];
      if (kind > 1 || h + 12 > n) continue;
      int pixel = kind == 0;
      size_t lead = pixel ? 40 : 872;
      uint32_t cs = be32(z + h + 4), ps = be32(z + h + 8);
      if (!(cs >= 12 && cs < 0x10000 && ps > 0 && ps < 0x100000) || h < lead || h - lead < ps || h + cs > n) {
        ++bad;
        continue;
      }
      size_t obj = h - lead;
      int zero = 1;
      for (size_t i = obj; i < h; ++i) if (z[i]) { zero = 0; break; }
      if (!zero) { ++bad; continue; }
      uint8_t* blob = malloc(cs + ps);
      memcpy(blob, z + h, cs);
      memcpy(blob + cs, z + obj - ps, ps);
      ++found;
      uint64_t hsh = XXH3_64bits(blob, cs + ps);
      if (set_add(hsh)) {
        ++fresh;
        char path[4096];
        snprintf(path, sizeof path, "%s/%s_%016llx.bin", out, pixel ? "ps" : "vs", (unsigned long long)hsh);
        FILE* o = fopen(path, "wb");
        if (!o || fwrite(blob, 1, cs + ps, o) != cs + ps) { perror(path); return 1; }
        fclose(o);
      }
      free(blob);
    }
    const char* base = strrchr(argv[a], '/');
    const char* base2 = strrchr(argv[a], '\\');
    if (base2 > base) base = base2;
    printf("%s: %u shaders, %u new, %u unreadable\n", base ? base + 1 : argv[a], found, fresh, bad);
    free(z);
  }
  printf("%zu distinct containers\n", set_n);
  return 0;
}
