/*
 * ADAPTED FROM:
 *
 * The Python Imaging Library
 *
 * decoder for DXTn-compressed data
 *
 * Format documentation:
 *   https://web.archive.org/web/20170802060935/http://oss.sgi.com/projects/ogl-sample/registry/EXT/texture_compression_s3tc.txt
 *
 * The contents of this file are in the public domain (CC0)
 * Full text of the CC0 license:
 *   https://creativecommons.org/publicdomain/zero/1.0/
 *
 * ADAPTATIONS FOR JPEGView-nt:
 * - Replaced Pillow-specific Imaging/ImagingCodecState types with DecodeState.
 * - Output is written to a 32bpp BGRA buffer with 64-bit size_t indexing and
 *   per-pixel bounds clipping for non-multiple-of-4 dimensions.
 * - Eliminated signed left-shift UB, added 16-byte block bounds guards in
 *   get_bit/get_bits, added NaN-safe clamping and explicit opaque alpha in BC6H,
 *   and supported signed BC4S/BC5S/BC6H_SF16 decoding.
 */

#include "stdafx.h"
#include "BcnDecode.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

constexpr int kBcnBptcBlockBytes = 16; // BC6H and BC7 blocks are always 16 bytes (128 bits)

struct rgba {
    uint8_t r, g, b, a;
};

struct lum {
    uint8_t l;
};

struct bc1_color {
    uint16_t c0, c1;
};

struct bc3_alpha {
    uint8_t a0, a1;
    uint8_t lut[6];
};

struct bc5s_alpha {
    int8_t a0, a1;
    uint8_t lut[6];
};

// Unsigned little-endian loads avoid signed left-shift UB on the high byte.
inline uint16_t load16(const uint8_t* p) {
    return static_cast<uint16_t>(static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8u));
}

void bc1_color_load(bc1_color* dst, const uint8_t* src) {
    dst->c0 = load16(src);
    dst->c1 = load16(src + 2);
}

rgba decode_565(uint16_t x) {
    rgba c;
    uint32_t r = (static_cast<uint32_t>(x) & 0xf800u) >> 8u;
    r |= r >> 5u;
    c.r = static_cast<uint8_t>(r);
    uint32_t g = (static_cast<uint32_t>(x) & 0x07e0u) >> 3u;
    g |= g >> 6u;
    c.g = static_cast<uint8_t>(g);
    uint32_t b = (static_cast<uint32_t>(x) & 0x001fu) << 3u;
    b |= b >> 5u;
    c.b = static_cast<uint8_t>(b);
    c.a = 0xffu;
    return c;
}

void decode_bc1_color(rgba* dst, const uint8_t* src, int separate_alpha) {
    bc1_color col;
    rgba p[4];
    bc1_color_load(&col, src);

    p[0] = decode_565(col.c0);
    p[1] = decode_565(col.c1);
    const uint32_t r0 = p[0].r, g0 = p[0].g, b0 = p[0].b;
    const uint32_t r1 = p[1].r, g1 = p[1].g, b1 = p[1].b;

    /* NOTE: BC2 and BC3 reuse BC1 color blocks but always act like c0 > c1 */
    if (col.c0 > col.c1 || separate_alpha) {
        p[2].r = static_cast<uint8_t>((2u * r0 + 1u * r1) / 3u);
        p[2].g = static_cast<uint8_t>((2u * g0 + 1u * g1) / 3u);
        p[2].b = static_cast<uint8_t>((2u * b0 + 1u * b1) / 3u);
        p[2].a = 0xffu;
        p[3].r = static_cast<uint8_t>((1u * r0 + 2u * r1) / 3u);
        p[3].g = static_cast<uint8_t>((1u * g0 + 2u * g1) / 3u);
        p[3].b = static_cast<uint8_t>((1u * b0 + 2u * b1) / 3u);
        p[3].a = 0xffu;
    } else {
        p[2].r = static_cast<uint8_t>((r0 + r1) / 2u);
        p[2].g = static_cast<uint8_t>((g0 + g1) / 2u);
        p[2].b = static_cast<uint8_t>((b0 + b1) / 2u);
        p[2].a = 0xffu;
        p[3].r = 0u;
        p[3].g = 0u;
        p[3].b = 0u;
        p[3].a = 0u;
    }
    for (int n = 0; n < 4; n++) {
        for (int o = 0; o < 4; o++) {
            uint32_t cw = 3u & (static_cast<uint32_t>(src[4 + n]) >> (2u * static_cast<uint32_t>(o)));
            dst[n * 4 + o] = p[cw];
        }
    }
}

void decode_bc3_alpha(uint8_t* dst, const uint8_t* src, size_t stride, size_t o, bool isSigned) {
    uint32_t a0 = 0u;
    uint32_t a1 = 0u;
    uint32_t lut1 = 0u;
    uint32_t lut2 = 0u;
    if (isSigned) {
        bc5s_alpha b;
        memcpy(&b, src, sizeof(bc5s_alpha));
        a0 = static_cast<uint32_t>(static_cast<int>(b.a0) + 128);
        a1 = static_cast<uint32_t>(static_cast<int>(b.a1) + 128);
        lut1 = static_cast<uint32_t>(b.lut[0]) | (static_cast<uint32_t>(b.lut[1]) << 8u) | (static_cast<uint32_t>(b.lut[2]) << 16u);
        lut2 = static_cast<uint32_t>(b.lut[3]) | (static_cast<uint32_t>(b.lut[4]) << 8u) | (static_cast<uint32_t>(b.lut[5]) << 16u);
    } else {
        bc3_alpha b;
        memcpy(&b, src, sizeof(bc3_alpha));
        a0 = b.a0;
        a1 = b.a1;
        lut1 = static_cast<uint32_t>(b.lut[0]) | (static_cast<uint32_t>(b.lut[1]) << 8u) | (static_cast<uint32_t>(b.lut[2]) << 16u);
        lut2 = static_cast<uint32_t>(b.lut[3]) | (static_cast<uint32_t>(b.lut[4]) << 8u) | (static_cast<uint32_t>(b.lut[5]) << 16u);
    }

    uint8_t a[8];
    a[0] = static_cast<uint8_t>(a0);
    a[1] = static_cast<uint8_t>(a1);
    if (a0 > a1) {
        a[2] = static_cast<uint8_t>((6u * a0 + 1u * a1) / 7u);
        a[3] = static_cast<uint8_t>((5u * a0 + 2u * a1) / 7u);
        a[4] = static_cast<uint8_t>((4u * a0 + 3u * a1) / 7u);
        a[5] = static_cast<uint8_t>((3u * a0 + 4u * a1) / 7u);
        a[6] = static_cast<uint8_t>((2u * a0 + 5u * a1) / 7u);
        a[7] = static_cast<uint8_t>((1u * a0 + 6u * a1) / 7u);
    } else {
        a[2] = static_cast<uint8_t>((4u * a0 + 1u * a1) / 5u);
        a[3] = static_cast<uint8_t>((3u * a0 + 2u * a1) / 5u);
        a[4] = static_cast<uint8_t>((2u * a0 + 3u * a1) / 5u);
        a[5] = static_cast<uint8_t>((1u * a0 + 4u * a1) / 5u);
        a[6] = 0u;
        a[7] = 0xffu;
    }
    for (int n = 0; n < 8; n++) {
        uint32_t aw = 7u & (lut1 >> (3u * static_cast<uint32_t>(n)));
        dst[stride * static_cast<size_t>(n) + o] = a[aw];
    }
    for (int n = 0; n < 8; n++) {
        uint32_t aw = 7u & (lut2 >> (3u * static_cast<uint32_t>(n)));
        dst[stride * static_cast<size_t>(8 + n) + o] = a[aw];
    }
}

void decode_bc1_block(rgba* col, const uint8_t* src) {
    decode_bc1_color(col, src, 0);
}

void decode_bc2_block(rgba* col, const uint8_t* src) {
    decode_bc1_color(col, src + 8, 1);
    for (int n = 0; n < 16; n++) {
        int bitI = n * 4;
        int byI = bitI >> 3;
        uint32_t av = 0xfu & (static_cast<uint32_t>(src[byI]) >> (bitI & 7));
        av = (av << 4u) | av;
        col[n].a = static_cast<uint8_t>(av);
    }
}

void decode_bc3_block(rgba* col, const uint8_t* src) {
    decode_bc1_color(col, src + 8, 1);
    decode_bc3_alpha(reinterpret_cast<uint8_t*>(col), src, sizeof(col[0]), 3u, false);
}

void decode_bc4_block(lum* col, const uint8_t* src, bool isSigned) {
    decode_bc3_alpha(reinterpret_cast<uint8_t*>(col), src, sizeof(col[0]), 0u, isSigned);
}

void decode_bc5_block(rgba* col, const uint8_t* src, bool isSigned) {
    decode_bc3_alpha(reinterpret_cast<uint8_t*>(col), src, sizeof(col[0]), 0u, isSigned);
    decode_bc3_alpha(reinterpret_cast<uint8_t*>(col), src + 8, sizeof(col[0]), 1u, isSigned);
}

/* BC6 and BC7 are described here:
   https://www.khronos.org/registry/OpenGL/extensions/ARB/ARB_texture_compression_bptc.txt
 */

// Bounds-guarded bit readers: only called by BC6H/BC7 where src points to a 16-byte block.
uint8_t get_bit(const uint8_t* src, int bit) {
    if (bit < 0) {
        return 0u;
    }
    int by = bit >> 3;
    if (by >= kBcnBptcBlockBytes) {
        return 0u;
    }
    return static_cast<uint8_t>((src[by] >> (bit & 7)) & 1u);
}

uint8_t get_bits(const uint8_t* src, int bit, int count) {
    if (count <= 0 || count > 8 || bit < 0) {
        return 0u;
    }
    int by = bit >> 3;
    int shift = bit & 7;
    if (by >= kBcnBptcBlockBytes) {
        return 0u;
    }
    const uint32_t mask = (1u << static_cast<uint32_t>(count)) - 1u;
    if (shift + count <= 8) {
        return static_cast<uint8_t>((static_cast<uint32_t>(src[by]) >> static_cast<uint32_t>(shift)) & mask);
    }
    if (by + 1 >= kBcnBptcBlockBytes) {
        return static_cast<uint8_t>((static_cast<uint32_t>(src[by]) >> static_cast<uint32_t>(shift)) & mask);
    }
    uint32_t x = static_cast<uint32_t>(src[by]) | (static_cast<uint32_t>(src[by + 1]) << 8u);
    return static_cast<uint8_t>((x >> static_cast<uint32_t>(shift)) & mask);
}

/* BC7 */
typedef struct {
    char ns;
    char pb;
    char rb;
    char isb;
    char cb;
    char ab;
    char epb;
    char spb;
    char ib;
    char ib2;
} bc7_mode_info;

static const bc7_mode_info bc7_modes[] = {
    {3, 4, 0, 0, 4, 0, 1, 0, 3, 0},
    {2, 6, 0, 0, 6, 0, 0, 1, 3, 0},
    {3, 6, 0, 0, 5, 0, 0, 0, 2, 0},
    {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 0, 2, 3},
    {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
    {1, 0, 0, 0, 7, 7, 1, 0, 4, 0},
    {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}
};

/* Subset indices:
   Table.P2, 1 bit per index */
static const uint16_t bc7_si2[] = {
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec,
    0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce,
    0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0,
    0x718e, 0x399c, 0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a,
    0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4,
    0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718,
    0xccf0, 0x0fcc, 0x7744, 0xee22
};

/* Table.P3, 2 bits per index */
static const uint32_t bc7_si3[] = {
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0,
    0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4,
    0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454,
    0x6a6a4040, 0xa4a45000, 0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400,
    0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000, 0x5090a0a8, 0xa8a09050,
    0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444,
    0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444,
    0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000,
    0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44,
    0x2a4a5254
};

/* Anchor indices:
   Table.A2 */
static const char bc7_ai0[] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
                               15, 15, 15, 15, 2,  8,  2,  2,  8,  8,  15, 2,  8,
                               2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15,
                               15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2,  6,  8,
                               15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2,  15};

/* Table.A3a */
static const char bc7_ai1[] = {3,  3,  15, 15, 8,  3,  15, 15, 8,  8,  6,  6,  6,
                               5,  3,  3,  3,  3,  8,  15, 3,  3,  6,  10, 5,  8,
                               8,  6,  8,  5,  15, 15, 8,  15, 3,  5,  6,  10, 8,
                               15, 15, 3,  15, 5,  15, 15, 15, 15, 3,  15, 5,  5,
                               5,  8,  5,  10, 5,  10, 8,  13, 15, 12, 3,  3};

/* Table.A3b */
static const char bc7_ai2[] = {15, 8,  8,  3,  15, 15, 3,  8,  15, 15, 15, 15, 15,
                               15, 15, 8,  15, 8,  15, 3,  15, 8,  15, 8,  3,  15,
                               6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8,  9,
                               10, 6,  15, 8,  15, 3,  6,  6,  8,  15, 3,  15, 15,
                               15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};

/* Interpolation weights */
static const char bc7_weights2[] = {0, 21, 43, 64};
static const char bc7_weights3[] = {0, 9, 18, 27, 37, 46, 55, 64};
static const char bc7_weights4[] = {
    0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64
};

const char* bc7_get_weights(int n) {
    if (n == 2) {
        return bc7_weights2;
    }
    if (n == 3) {
        return bc7_weights3;
    }
    return bc7_weights4;
}

int bc7_get_subset(int ns, int partition, int n) {
    if (ns == 2) {
        return static_cast<int>(1u & (static_cast<uint32_t>(bc7_si2[partition]) >> static_cast<uint32_t>(n)));
    }
    if (ns == 3) {
        return static_cast<int>(3u & (bc7_si3[partition] >> static_cast<uint32_t>(2 * n)));
    }
    return 0;
}

uint8_t expand_quantized(uint8_t v, int bits) {
    if (bits <= 0 || bits >= 8) {
        return v;
    }
    uint32_t x = static_cast<uint32_t>(v) << static_cast<uint32_t>(8 - bits);
    return static_cast<uint8_t>(x | (x >> static_cast<uint32_t>(bits)));
}

void bc7_lerp(rgba* dst, const rgba* e, int s0, int s1) {
    int t0 = 64 - s0;
    int t1 = 64 - s1;
    dst->r = static_cast<uint8_t>((t0 * e[0].r + s0 * e[1].r + 32) >> 6);
    dst->g = static_cast<uint8_t>((t0 * e[0].g + s0 * e[1].g + 32) >> 6);
    dst->b = static_cast<uint8_t>((t0 * e[0].b + s0 * e[1].b + 32) >> 6);
    dst->a = static_cast<uint8_t>((t1 * e[0].a + s1 * e[1].a + 32) >> 6);
}

void decode_bc7_block(rgba* col, const uint8_t* src) {
    rgba endpoints[6]{};
    int bit = 0;
    int modeByte = src[0];
    if (!modeByte) {
        /* Degenerate case when no mode bits are set (opaque black per BPTC spec). */
        for (int i = 0; i < 16; i++) {
            col[i].r = col[i].g = col[i].b = 0u;
            col[i].a = 255u;
        }
        return;
    }
    while (bit < 8 && !(modeByte & (1 << bit))) {
        bit++;
    }
    if (bit >= 8) {
        for (int i = 0; i < 16; i++) {
            col[i].r = col[i].g = col[i].b = 0u;
            col[i].a = 255u;
        }
        return;
    }
    int mode = bit;
    bit++;
    const bc7_mode_info* info = &bc7_modes[mode];
    int cb = info->cb;
    int ab = info->ab;
    const char* cw = bc7_get_weights(info->ib);
    const char* aw = bc7_get_weights((ab && info->ib2) ? info->ib2 : info->ib);

#define LOAD(DST, N)              \
    DST = get_bits(src, bit, N);  \
    bit += (N)
    uint8_t partition = 0u, rotation = 0u, index_sel = 0u, val = 0u;
    LOAD(partition, info->pb);
    LOAD(rotation, info->rb);
    LOAD(index_sel, info->isb);
    int numep = info->ns << 1;

    /* red */
    for (int i = 0; i < numep; i++) {
        LOAD(val, cb);
        endpoints[i].r = val;
    }
    /* green */
    for (int i = 0; i < numep; i++) {
        LOAD(val, cb);
        endpoints[i].g = val;
    }
    /* blue */
    for (int i = 0; i < numep; i++) {
        LOAD(val, cb);
        endpoints[i].b = val;
    }
    /* alpha */
    for (int i = 0; i < numep; i++) {
        if (ab) {
            LOAD(val, ab);
        } else {
            val = 255u;
        }
        endpoints[i].a = val;
    }

    /* p-bits */
#define ASSIGN_P(x) x = static_cast<uint8_t>((static_cast<uint32_t>(x) << 1u) | val)
    if (info->epb) {
        /* per endpoint */
        cb++;
        if (ab) {
            ab++;
        }
        for (int i = 0; i < numep; i++) {
            LOAD(val, 1);
            ASSIGN_P(endpoints[i].r);
            ASSIGN_P(endpoints[i].g);
            ASSIGN_P(endpoints[i].b);
            if (ab) {
                ASSIGN_P(endpoints[i].a);
            }
        }
    }
    if (info->spb) {
        /* per subset */
        cb++;
        if (ab) {
            ab++;
        }
        for (int i = 0; i < numep; i += 2) {
            LOAD(val, 1);
            for (int j = 0; j < 2; j++) {
                ASSIGN_P(endpoints[i + j].r);
                ASSIGN_P(endpoints[i + j].g);
                ASSIGN_P(endpoints[i + j].b);
                if (ab) {
                    ASSIGN_P(endpoints[i + j].a);
                }
            }
        }
    }
#undef ASSIGN_P
#define EXPAND(x, b) x = expand_quantized(x, b)
    for (int i = 0; i < numep; i++) {
        EXPAND(endpoints[i].r, cb);
        EXPAND(endpoints[i].g, cb);
        EXPAND(endpoints[i].b, cb);
        if (ab) {
            EXPAND(endpoints[i].a, ab);
        }
    }
#undef EXPAND
#undef LOAD

    int cibit = bit;
    int aibit = cibit + 16 * info->ib - info->ns;
    for (int i = 0; i < 16; i++) {
        int s = bc7_get_subset(info->ns, partition, i) << 1;
        int ib = info->ib;
        if (i == 0) {
            ib--;
        } else if (info->ns == 2) {
            if (i == bc7_ai0[partition]) {
                ib--;
            }
        } else if (info->ns == 3) {
            if (i == bc7_ai1[partition]) {
                ib--;
            } else if (i == bc7_ai2[partition]) {
                ib--;
            }
        }
        int i0 = get_bits(src, cibit, ib);
        cibit += ib;

        if (ab && info->ib2) {
            int ib2 = info->ib2;
            if (ib2 && i == 0) {
                ib2--;
            }
            int i1 = get_bits(src, aibit, ib2);
            aibit += ib2;
            if (index_sel) {
                bc7_lerp(&col[i], &endpoints[s], aw[i1], cw[i0]);
            } else {
                bc7_lerp(&col[i], &endpoints[s], cw[i0], aw[i1]);
            }
        } else {
            bc7_lerp(&col[i], &endpoints[s], cw[i0], cw[i0]);
        }
#define ROTATE(x, y) \
    val = x;         \
    x = y;           \
    y = val
        if (rotation == 1u) {
            ROTATE(col[i].r, col[i].a);
        } else if (rotation == 2u) {
            ROTATE(col[i].g, col[i].a);
        } else if (rotation == 3u) {
            ROTATE(col[i].b, col[i].a);
        }
#undef ROTATE
    }
}

/* BC6 */
typedef struct {
    char ns;  /* number of subsets (also called regions) */
    char tr;  /* whether endpoints are delta-compressed */
    char pb;  /* partition bits */
    char epb; /* endpoint bits */
    char rb;  /* red bits (delta) */
    char gb;  /* green bits (delta) */
    char bb;  /* blue bits (delta) */
} bc6_mode_info;

static const bc6_mode_info bc6_modes[] = {
    // 00
    {2, 1, 5, 10, 5, 5, 5},
    // 01
    {2, 1, 5, 7, 6, 6, 6},
    // 10
    {2, 1, 5, 11, 5, 4, 4},
    {2, 1, 5, 11, 4, 5, 4},
    {2, 1, 5, 11, 4, 4, 5},
    {2, 1, 5, 9, 5, 5, 5},
    {2, 1, 5, 8, 6, 5, 5},
    {2, 1, 5, 8, 5, 6, 5},
    {2, 1, 5, 8, 5, 5, 6},
    {2, 0, 5, 6, 6, 6, 6},
    // 11
    {1, 0, 0, 10, 10, 10, 10},
    {1, 1, 0, 11, 9, 9, 9},
    {1, 1, 0, 12, 8, 8, 8},
    {1, 1, 0, 16, 4, 4, 4}
};

/* Table.F, encoded as a sequence of bit indices */
static const uint8_t bc6_bit_packings[][75] = {
    {116, 132, 180, 0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   16,  17,
     18,  19,  20,  21,  22,  23,  24,  25,  32,  33,  34,  35,  36,  37,  38,
     39,  40,  41,  48,  49,  50,  51,  52,  164, 112, 113, 114, 115, 64,  65,
     66,  67,  68,  176, 160, 161, 162, 163, 80,  81,  82,  83,  84,  177, 128,
     129, 130, 131, 96,  97,  98,  99,  100, 178, 144, 145, 146, 147, 148, 179},
    {117, 164, 165, 0,  1,   2,   3,   4,   5,   6,   176, 177, 132, 16,  17,
     18,  19,  20,  21, 22,  133, 178, 116, 32,  33,  34,  35,  36,  37,  38,
     179, 181, 180, 48, 49,  50,  51,  52,  53,  112, 113, 114, 115, 64,  65,
     66,  67,  68,  69, 160, 161, 162, 163, 80,  81,  82,  83,  84,  85,  128,
     129, 130, 131, 96, 97,  98,  99,  100, 101, 144, 145, 146, 147, 148, 149},
    {0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   16,  17,  18,  19,  20,
     21,  22,  23,  24,  25,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,
     48,  49,  50,  51,  52,  10,  112, 113, 114, 115, 64,  65,  66,  67,  26,
     176, 160, 161, 162, 163, 80,  81,  82,  83,  42,  177, 128, 129, 130, 131,
     96,  97,  98,  99,  100, 178, 144, 145, 146, 147, 148, 179},
    {0,  1,   2,   3,   4,   5,   6,   7,   8,   9,   16,  17,  18,  19,  20,
     21, 22,  23,  24,  25,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,
     48, 49,  50,  51,  10,  164, 112, 113, 114, 115, 64,  65,  66,  67,  68,
     26, 160, 161, 162, 163, 80,  81,  82,  83,  42,  177, 128, 129, 130, 131,
     96, 97,  98,  99,  176, 178, 144, 145, 146, 147, 116, 179},
    {0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   16,  17,  18,  19,  20,
     21,  22,  23,  24,  25,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,
     48,  49,  50,  51,  10,  132, 112, 113, 114, 115, 64,  65,  66,  67,  26,
     176, 160, 161, 162, 163, 80,  81,  82,  83,  84,  42,  128, 129, 130, 131,
     96,  97,  98,  99,  177, 178, 144, 145, 146, 147, 180, 179},
    {0,   1,   2,   3,   4,   5,   6,   7,   8,   132, 16,  17,  18,  19,  20,
     21,  22,  23,  24,  116, 32,  33,  34,  35,  36,  37,  38,  39,  40,  180,
     48,  49,  50,  51,  52,  164, 112, 113, 114, 115, 64,  65,  66,  67,  68,
     176, 160, 161, 162, 163, 80,  81,  82,  83,  84,  177, 128, 129, 130, 131,
     96,  97,  98,  99,  100, 178, 144, 145, 146, 147, 148, 179},
    {0,   1,   2,   3,   4,   5,   6,   7,   164, 132, 16,  17,  18,  19,  20,
     21,  22,  23,  178, 116, 32,  33,  34,  35,  36,  37,  38,  39,  179, 180,
     48,  49,  50,  51,  52,  53,  112, 113, 114, 115, 64,  65,  66,  67,  68,
     176, 160, 161, 162, 163, 80,  81,  82,  83,  84,  177, 128, 129, 130, 131,
     96,  97,  98,  99,  100, 101, 144, 145, 146, 147, 148, 149},
    {0,  1,   2,   3,   4,   5,   6,   7,   176, 132, 16,  17,  18,  19,  20,
     21, 22,  23,  117, 116, 32,  33,  34,  35,  36,  37,  38,  39,  165, 180,
     48, 49,  50,  51,  52,  164, 112, 113, 114, 115, 64,  65,  66,  67,  68,
     69, 160, 161, 162, 163, 80,  81,  82,  83,  84,  177, 128, 129, 130, 131,
     96, 97,  98,  99,  100, 178, 144, 145, 146, 147, 148, 179},
    {0,   1,   2,   3,   4,   5,   6,   7,   177, 132, 16,  17,  18,  19,  20,
     21,  22,  23,  133, 116, 32,  33,  34,  35,  36,  37,  38,  39,  181, 180,
     48,  49,  50,  51,  52,  164, 112, 113, 114, 115, 64,  65,  66,  67,  68,
     176, 160, 161, 162, 163, 80,  81,  82,  83,  84,  85,  128, 129, 130, 131,
     96,  97,  98,  99,  100, 178, 144, 145, 146, 147, 148, 179},
    {0,  1,   2,   3,   4,   5,   164, 176, 177, 132, 16,  17,  18,  19,  20,
     21, 117, 133, 178, 116, 32,  33,  34,  35,  36,  37,  165, 179, 181, 180,
     48, 49,  50,  51,  52,  53,  112, 113, 114, 115, 64,  65,  66,  67,  68,
     69, 160, 161, 162, 163, 80,  81,  82,  83,  84,  85,  128, 129, 130, 131,
     96, 97,  98,  99,  100, 101, 144, 145, 146, 147, 148, 149},
    {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
     32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57,
     64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89},
    {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
     32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 48, 49, 50, 51, 52, 53, 54, 55, 56, 10,
     64, 65, 66, 67, 68, 69, 70, 71, 72, 26, 80, 81, 82, 83, 84, 85, 86, 87, 88, 42},
    {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
     32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 48, 49, 50, 51, 52, 53, 54, 55, 11, 10,
     64, 65, 66, 67, 68, 69, 70, 71, 27, 26, 80, 81, 82, 83, 84, 85, 86, 87, 43, 42},
    {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
     32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 48, 49, 50, 51, 15, 14, 13, 12, 11, 10,
     64, 65, 66, 67, 31, 30, 29, 28, 27, 26, 80, 81, 82, 83, 47, 46, 45, 44, 43, 42}
};

// Unsigned shift avoids negative left-shift UB in C++17.
void bc6_sign_extend(uint16_t* v, int prec) {
    if (prec <= 0 || prec >= 16) {
        return;
    }
    uint32_t ux = *v;
    if (ux & (1u << static_cast<uint32_t>(prec - 1))) {
        ux |= (~0u << static_cast<uint32_t>(prec));
    }
    *v = static_cast<uint16_t>(ux);
}

int bc6_unquantize(uint16_t v, int prec, bool isSigned) {
    if (!isSigned) {
        int x = v;
        if (prec >= 15) {
            return x;
        }
        if (x == 0) {
            return 0;
        }
        if (x == ((1 << prec) - 1)) {
            return 0xffff;
        }
        return ((x << 15) + 0x4000) >> (prec - 1);
    } else {
        int s = 0;
        int x = static_cast<int16_t>(v);
        if (prec >= 16) {
            return x;
        }
        if (x < 0) {
            s = 1;
            x = -x;
        }
        if (x != 0) {
            if (x >= ((1 << (prec - 1)) - 1)) {
                x = 0x7fff;
            } else {
                x = ((x << 15) + 0x4000) >> (prec - 1);
            }
        }
        return s ? -x : x;
    }
}

float half_to_float(uint16_t h) {
    /* https://gist.github.com/rygorous/2144712 */
    union {
        uint32_t u;
        float f;
    } o, m;
    m.u = 0x77800000u;
    o.u = static_cast<uint32_t>(h & 0x7fffu) << 13u;
    o.f *= m.f;
    m.u = 0x47800000u;
    if (o.f >= m.f) {
        o.u |= 255u << 23u;
    }
    o.u |= static_cast<uint32_t>(h & 0x8000u) << 16u;
    return o.f;
}

float bc6_finalize(int v, bool isSigned) {
    if (isSigned) {
        if (v < 0) {
            v = ((-v) * 31) / 32;
            return half_to_float(static_cast<uint16_t>(0x8000u | static_cast<uint32_t>(v)));
        }
        return half_to_float(static_cast<uint16_t>((v * 31) / 32));
    }
    return half_to_float(static_cast<uint16_t>((v * 31) / 64));
}

// NaN-safe clamp: !(value > 0.0f) maps NaN, -Inf, and negative values to 0.
uint8_t bc6_clamp(float value) {
    if (!(value > 0.0f)) {
        return 0u;
    }
    if (value >= 1.0f) {
        return 255u;
    }
    return static_cast<uint8_t>(value * 255.0f + 0.5f);
}

void bc6_lerp(rgba* col, const int* e0, const int* e1, int s, bool isSigned) {
    int t = 64 - s;
    int r = (e0[0] * t + e1[0] * s) >> 6;
    int g = (e0[1] * t + e1[1] * s) >> 6;
    int b = (e0[2] * t + e1[2] * s) >> 6;
    col->r = bc6_clamp(bc6_finalize(r, isSigned));
    col->g = bc6_clamp(bc6_finalize(g, isSigned));
    col->b = bc6_clamp(bc6_finalize(b, isSigned));
    col->a = 255u;
}

void decode_bc6_block(rgba* col, const uint8_t* src, bool isSigned) {
    uint16_t endpoints[12]{};
    int ueps[12]{};
    int bit = 5;
    int epbits = 75;
    int ib = 3;
    int mode = src[0] & 0x1f;
    if ((mode & 3) == 0 || (mode & 3) == 1) {
        mode &= 3;
        bit = 2;
    } else if ((mode & 3) == 2) {
        mode = 2 + (mode >> 2);
        epbits = 72;
    } else {
        mode = 10 + (mode >> 2);
        epbits = 60;
        ib = 4;
    }
    if (mode >= 14) {
        /* Invalid BC6H block: emit opaque black per BPTC convention. */
        for (int i = 0; i < 16; i++) {
            col[i].r = col[i].g = col[i].b = 0u;
            col[i].a = 255u;
        }
        return;
    }
    const bc6_mode_info* info = &bc6_modes[mode];
    const char* cw = bc7_get_weights(ib);
    int numep = info->ns == 2 ? 12 : 6;
    for (int i = 0; i < epbits; i++) {
        int di = bc6_bit_packings[mode][i];
        int dw = di >> 4;
        di &= 15;
        endpoints[dw] |= static_cast<uint16_t>(static_cast<uint32_t>(get_bit(src, bit + i)) << static_cast<uint32_t>(di));
    }
    bit += epbits;
    uint8_t partition = get_bits(src, bit, info->pb);
    bit += info->pb;
    uint32_t mask = (1u << static_cast<uint32_t>(info->epb)) - 1u;
    if (isSigned) { /* sign-extend e0 if signed */
        bc6_sign_extend(&endpoints[0], info->epb);
        bc6_sign_extend(&endpoints[1], info->epb);
        bc6_sign_extend(&endpoints[2], info->epb);
    }
    if (isSigned || info->tr) { /* sign-extend e1,2,3 if signed or deltas */
        for (int i = 3; i < numep; i += 3) {
            bc6_sign_extend(&endpoints[i], info->rb);
            bc6_sign_extend(&endpoints[i + 1], info->gb);
            bc6_sign_extend(&endpoints[i + 2], info->bb);
        }
    }
    if (info->tr) { /* apply deltas */
        for (int i = 3; i < numep; i += 3) {
            endpoints[i] = static_cast<uint16_t>((static_cast<uint32_t>(endpoints[i]) + static_cast<uint32_t>(endpoints[0])) & mask);
            endpoints[i + 1] = static_cast<uint16_t>((static_cast<uint32_t>(endpoints[i + 1]) + static_cast<uint32_t>(endpoints[1])) & mask);
            endpoints[i + 2] = static_cast<uint16_t>((static_cast<uint32_t>(endpoints[i + 2]) + static_cast<uint32_t>(endpoints[2])) & mask);
        }
    }
    for (int i = 0; i < numep; i++) {
        ueps[i] = bc6_unquantize(endpoints[i], info->epb, isSigned);
    }
    for (int i = 0; i < 16; i++) {
        int s = bc7_get_subset(info->ns, partition, i) * 6;
        int ib2 = ib;
        if (i == 0) {
            ib2--;
        } else if (info->ns == 2) {
            if (i == bc7_ai0[partition]) {
                ib2--;
            }
        }
        int i0 = get_bits(src, bit, ib2);
        bit += ib2;
        bc6_lerp(&col[i], &ueps[s], &ueps[s + 3], cw[i0], isSigned);
    }
}

// Writes a decoded 4x4 block into BGRA destination dst with per-pixel clipping and size_t indexing.
void put_block(uint8_t* dst, DecodeState* state, const uint8_t* col, size_t sz) {
    const int width = state->xsize;
    const int height = state->ysize;
    const int xmax = width + state->xoff;
    const size_t chan = static_cast<size_t>(state->outNumChannels);

    for (int i = 0; i < 4; i++) {
        int py = state->y + i;
        if (py < 0 || py >= height) {
            continue;
        }
        for (int j = 0; j < 4; j++) {
            int px = state->x + j;
            if (px < 0 || px >= width) {
                continue;
            }
            size_t src_idx = (static_cast<size_t>(i) * 4u + static_cast<size_t>(j)) * sz;
            size_t dst_idx = (static_cast<size_t>(py) * static_cast<size_t>(width) + static_cast<size_t>(px)) * chan;
            if (state->inNumChannels == 1) {
                uint8_t l = col[src_idx];
                dst[dst_idx + 0u] = l;
                dst[dst_idx + 1u] = l;
                dst[dst_idx + 2u] = l;
                dst[dst_idx + 3u] = 255u;
            } else if (state->inNumChannels == 2) {
                dst[dst_idx + 0u] = 0u;
                dst[dst_idx + 1u] = col[src_idx + 1u];
                dst[dst_idx + 2u] = col[src_idx + 0u];
                dst[dst_idx + 3u] = 255u;
            } else if (state->inNumChannels == 3) {
                dst[dst_idx + 0u] = col[src_idx + 2u];
                dst[dst_idx + 1u] = col[src_idx + 1u];
                dst[dst_idx + 2u] = col[src_idx + 0u];
                dst[dst_idx + 3u] = 255u;
            } else {
                dst[dst_idx + 0u] = col[src_idx + 2u];
                dst[dst_idx + 1u] = col[src_idx + 1u];
                dst[dst_idx + 2u] = col[src_idx + 0u];
                dst[dst_idx + 3u] = col[src_idx + 3u];
            }
        }
    }

    state->x += 4;
    if (state->x >= xmax) {
        state->y += 4;
        state->x = state->xoff;
    }
}

bool decode_bcn(const uint8_t* src, uint8_t* dst, DecodeState* state, size_t bytes) {
    const int ymax = state->ysize + state->yoff;
    const uint8_t* ptr = src;
    switch (state->n) {

#define DECODE_LOOP(NN, SZ, TY)                                                           \
    case NN:                                                                              \
        if (state->bytesPerBlock != (SZ)) return false;                                   \
        while (bytes >= static_cast<size_t>(SZ)) {                                       \
            TY col[16]{};                                                               \
            decode_bc##NN##_block(col, ptr);                                              \
            put_block(dst, state, reinterpret_cast<const uint8_t*>(col), sizeof(col[0])); \
            ptr += (SZ);                                                                  \
            bytes -= static_cast<size_t>(SZ);                                             \
            if (state->y >= ymax) {                                                      \
                return true;                                                              \
            }                                                                            \
        }                                                                                \
        break

        DECODE_LOOP(1, 8, rgba);
        DECODE_LOOP(2, 16, rgba);
        DECODE_LOOP(3, 16, rgba);
    case 4:
        if (state->bytesPerBlock != 8) return false;
        while (bytes >= 8u) {
            lum col[16]{};
            decode_bc4_block(col, ptr, state->isSigned);
            put_block(dst, state, reinterpret_cast<const uint8_t*>(col), sizeof(col[0]));
            ptr += 8u;
            bytes -= 8u;
            if (state->y >= ymax) {
                return true;
            }
        }
        break;
    case 5:
        if (state->bytesPerBlock != 16) return false;
        while (bytes >= 16u) {
            rgba col[16]{};
            decode_bc5_block(col, ptr, state->isSigned);
            put_block(dst, state, reinterpret_cast<const uint8_t*>(col), sizeof(col[0]));
            ptr += 16u;
            bytes -= 16u;
            if (state->y >= ymax) {
                return true;
            }
        }
        break;
    case 6:
        if (state->bytesPerBlock != 16) return false;
        while (bytes >= 16u) {
            rgba col[16]{};
            decode_bc6_block(col, ptr, state->isSigned);
            put_block(dst, state, reinterpret_cast<const uint8_t*>(col), sizeof(col[0]));
            ptr += 16u;
            bytes -= 16u;
            if (state->y >= ymax) {
                return true;
            }
        }
        break;
        DECODE_LOOP(7, 16, rgba);
#undef DECODE_LOOP
    default:
        return false;
    }
    return state->y >= ymax;
}

} // namespace

bool ImagingBcnDecode(const uint8_t* src, uint8_t* dst, DecodeState* state, size_t bytes) {
    if (src == nullptr || dst == nullptr || state == nullptr) {
        return false;
    }
    if (state->xsize <= 0 || state->ysize <= 0 ||
        state->xoff != 0 || state->yoff != 0 ||
        state->outNumChannels != 4 ||
        state->inNumChannels < 1 || state->inNumChannels > 4) {
        return false;
    }
    return decode_bcn(src, dst, state, bytes);
}
