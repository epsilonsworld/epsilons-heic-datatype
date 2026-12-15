/* HEICIcon SOURCE/A,DEST/A
 *
 * Makes the default HEIC icon from the user's own def_jpeg.info: the OS4
 * true-colour images (FORM ICON / ARGB chunks) are decompressed, the "JPEG"
 * label is found and painted out, "HEIC" is drawn in its place with the
 * label's own colour, and the result is written to DEST.  Everything else in
 * the icon (default tool, positions, tooltypes) is copied unchanged.
 *
 * Nothing of the original artwork is shipped with the installer; only this
 * tool and its 6-pixel "HEIC" lettering (original work).
 *
 * Returns 0 on success, 5 if the icon isn't one it can relabel (no ARGB
 * images, no label found), 10 on a read/write error.  The installer copies
 * def_picture.info instead when this returns non-zero.
 *
 * Part of EPM HEIC datatype, (c) 2026 Steven Jeffery (Epsilon).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zlib.h"

static const char *VERSTAG = "$VER: HEICIcon 1.0 (15.12.2026)";

static const char *GLYPHS_H[6] = { "#..#", "#..#", "####", "#..#", "#..#", "#..#" };
static const char *GLYPHS_E[6] = { "####", "#...", "###.", "#...", "#...", "####" };
static const char *GLYPHS_I[6] = { "###",  ".#.",  ".#.",  ".#.",  ".#.",  "###"  };
static const char *GLYPHS_C[6] = { ".###", "#...", "#...", "#...", "#...", ".###" };

static unsigned be32(const unsigned char *p) { return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | p[3]; }
static void put32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

/* pixels are A,R,G,B bytes */
static int lum(const unsigned char *p) { return (p[1] * 299 + p[2] * 587 + p[3] * 114) / 1000; }

static int cmpint(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static int relabel(unsigned char *px, int w, int h)
{
    int x0r = w * 15 / 100, x1r = w * 85 / 100, y0r = h * 68 / 100, y1r = h * 92 / 100;
    int *vals = malloc(sizeof(int) * w * h), n = 0, bg, x, y;
    int bx0 = w, bx1 = -1, by0 = h, by1 = -1, cnt = 0;
    long sr = 0, sg = 0, sb = 0;
    unsigned char dark[4];
    if (!vals) return 0;
    for (y = y0r; y < y1r; y++)
        for (x = x0r; x < x1r; x++) {
            unsigned char *p = px + 4 * (y * w + x);
            if (p[0] > 200) vals[n++] = lum(p);
        }
    if (n == 0) { free(vals); return 0; }
    qsort(vals, n, sizeof(int), cmpint);
    bg = vals[n / 2];
    free(vals);
    for (y = y0r; y < y1r; y++)
        for (x = x0r; x < x1r; x++) {
            unsigned char *p = px + 4 * (y * w + x);
            if (p[0] > 200 && lum(p) < bg * 6 / 10) {
                if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                if (y < by0) by0 = y; if (y > by1) by1 = y;
                sr += p[1]; sg += p[2]; sb += p[3]; cnt++;
            }
        }
    if (cnt == 0) return 0;
    if (bx1 - bx0 + 1 < 10 || bx1 - bx0 + 1 > 30 || by1 - by0 + 1 < 5 || by1 - by0 + 1 > 12) return 0;
    if (bx0 - 3 < 0 || bx1 + 3 >= w || by0 - 1 < 0 || by1 + 1 >= h) return 0;
    dark[1] = sr / cnt; dark[2] = sg / cnt; dark[3] = sb / cnt;

    /* paint the old label out: interpolate each row between the pixels just outside it */
    for (y = by0 - 1; y <= by1 + 1; y++) {
        unsigned char L[4], R[4];
        memcpy(L, px + 4 * (y * w + bx0 - 3), 4);
        memcpy(R, px + 4 * (y * w + bx1 + 3), 4);
        for (x = bx0 - 2; x <= bx1 + 2; x++) {
            int span = (bx1 + 3) - (bx0 - 3), t = x - (bx0 - 3), c;
            unsigned char *p = px + 4 * (y * w + x);
            for (c = 0; c < 4; c++) p[c] = (unsigned char)((L[c] * (span - t) + R[c] * t + span / 2) / span);
        }
    }

    /* draw "HEIC" centred on the old label, top aligned with it */
    {
        const char **g[4] = { GLYPHS_H, GLYPHS_E, GLYPHS_I, GLYPHS_C };
        int total = 0, i, ox, gx;
        for (i = 0; i < 4; i++) total += (int)strlen(g[i][0]) + (i ? 1 : 0);
        ox = (bx0 + bx1 + 1) / 2 - total / 2;
        gx = ox;
        for (i = 0; i < 4; i++) {
            int gw = (int)strlen(g[i][0]), cx, cy;
            if (i) gx++;
            for (cy = 0; cy < 6; cy++)
                for (cx = 0; cx < gw; cx++)
                    if (g[i][cy][cx] == '#') {
                        int X = gx + cx, Y = by0 + cy;
                        unsigned char *p;
                        if (X < 0 || X >= w || Y < 0 || Y >= h) continue;
                        p = px + 4 * (Y * w + X);
                        p[0] = 255; p[1] = dark[1]; p[2] = dark[2]; p[3] = dark[3];
                    }
            gx += gw;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    FILE *f;
    unsigned char *d, *out, *o;
    long len, form, formEnd, j;
    int w = 0, h = 0, done = 0;

    (void)VERSTAG;
    if (argc != 3) { printf("Usage: HEICIcon <def_jpeg.info> <def_heic.info>\n"); return 10; }
    if (!(f = fopen(argv[1], "rb"))) { printf("HEICIcon: can't open %s\n", argv[1]); return 10; }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    d = malloc(len + 1);
    if (!d || fread(d, 1, len, f) != (size_t)len) { fclose(f); return 10; }
    fclose(f);

    for (form = 0; form + 12 <= len; form++)
        if (!memcmp(d + form, "FORM", 4) && !memcmp(d + form + 8, "ICON", 4)) break;
    if (form + 12 > len) { printf("HEICIcon: no true-colour images in %s\n", argv[1]); return 5; }
    formEnd = form + 8 + be32(d + form + 4);
    if (formEnd > len) return 5;

    out = malloc(len * 4 + 65536);
    if (!out) return 10;
    memcpy(out, d, form + 12);
    o = out + form + 12;
    for (j = form + 12; j + 8 <= formEnd; ) {
        unsigned clen = be32(d + j + 4);
        const unsigned char *body = d + j + 8;
        if (!memcmp(d + j, "FACE", 4) && clen >= 2) { w = body[0] + 1; h = body[1] + 1; }
        if (!memcmp(d + j, "ARGB", 4) && clen > 10 && w > 0) {
            uLongf rawlen = (uLongf)w * h * 4, zlen;
            unsigned char *raw = malloc(rawlen), *z;
            if (!raw || uncompress(raw, &rawlen, body + 10, clen - 10) != Z_OK || rawlen != (uLongf)w * h * 4) {
                printf("HEICIcon: can't unpack an image\n"); return 5;
            }
            if (!relabel(raw, w, h)) { printf("HEICIcon: no JPEG label found to replace\n"); return 5; }
            zlen = compressBound(rawlen);
            z = malloc(zlen);
            if (!z || compress2(z, &zlen, raw, rawlen, 9) != Z_OK) return 10;
            memcpy(o, "ARGB", 4); put32(o + 4, (unsigned)(zlen + 10));
            memcpy(o + 8, body, 4);                 /* keep the header's first word */
            put32(o + 12, (unsigned)(zlen - 1));    /* compressed size - 1 */
            o[16] = 0; o[17] = 0;
            memcpy(o + 18, z, zlen);
            o += 18 + zlen;
            if ((zlen + 10) & 1) *o++ = 0;
            free(raw); free(z);
            done++;
        } else {
            memcpy(o, d + j, 8 + clen + (clen & 1));
            o += 8 + clen + (clen & 1);
        }
        j += 8 + clen + (clen & 1);
    }
    if (!done) { printf("HEICIcon: no true-colour images in %s\n", argv[1]); return 5; }
    put32(out + form + 4, (unsigned)(o - (out + form + 8)));
    memcpy(o, d + formEnd, len - formEnd);          /* anything after the FORM */
    o += len - formEnd;

    if (!(f = fopen(argv[2], "wb"))) { printf("HEICIcon: can't write %s\n", argv[2]); return 10; }
    if (fwrite(out, 1, o - out, f) != (size_t)(o - out)) { fclose(f); return 10; }
    fclose(f);
    return 0;
}
