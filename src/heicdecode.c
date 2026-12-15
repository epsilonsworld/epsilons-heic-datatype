/*
 * HEICDecode - helper for heic.datatype (Epsilon's Photo Manager project)
 * Copyright (C) 2026 Steven "Epsilon" Jeffery, together with Claude AI.
 * Licensed under the GNU Lesser General Public License version 3 or later (see COPYING.LESSER).
 * Uses libheif (LGPL 3) and libde265 (LGPL 3).
 *
 * Usage: HEICDecode <in.heic> <out.ppm> [<max width> <max height>]
 * Decodes the primary image (rotation and mirroring applied) to 8-bit RGB and
 * writes it as a binary PPM. With a maximum size, a bigger picture is scaled
 * down to fit (aspect kept, each output pixel the average of its source area). Return codes: 0 ok, 10 not readable, 20 error.
 * Errors are printed to stderr as "HEICDecode: ...".
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libheif/heif.h>
#ifdef __amigaos4__
#include <proto/exec.h>
#include <proto/dos.h>
#endif

static const char ver[] __attribute__((used)) = "$VER: HEICDecode 1.1 (15.12.2026)";

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 5) {
        fprintf(stderr, "Usage: HEICDecode <in.heic> <out.ppm> [<max width> <max height>]\n");
        return 20;
    }
    const int maxw = argc == 5 ? atoi(argv[3]) : 0;
    const int maxh = argc == 5 ? atoi(argv[4]) : 0;
#ifdef __amigaos4__
    /* no "insert volume" requesters from a background helper */
    IDOS->SetProcWindow((APTR)-1);
#endif
    struct heif_context *ctx = heif_context_alloc();
    if (!ctx) { fprintf(stderr, "HEICDecode: out of memory\n"); return 20; }
    /* libheif's own decoding threads run outside clib4 and crashed when they ended */
    heif_context_set_max_decoding_threads(ctx, 0);

    struct heif_error e = heif_context_read_from_file(ctx, argv[1], NULL);
    if (e.code) {
        fprintf(stderr, "HEICDecode: cannot read %s: %s\n", argv[1], e.message);
        heif_context_free(ctx);
        return 10;
    }
    struct heif_image_handle *h = NULL;
    e = heif_context_get_primary_image_handle(ctx, &h);
    if (e.code) {
        fprintf(stderr, "HEICDecode: no image in %s: %s\n", argv[1], e.message);
        heif_context_free(ctx);
        return 10;
    }
    struct heif_image *img = NULL;
    e = heif_decode_image(h, &img, heif_colorspace_RGB, heif_chroma_interleaved_RGB, NULL);
    if (e.code) {
        fprintf(stderr, "HEICDecode: cannot decode %s: %s\n", argv[1], e.message);
        heif_image_handle_release(h);
        heif_context_free(ctx);
        return 10;
    }
    int stride = 0;
    const int w = heif_image_get_width(img, heif_channel_interleaved);
    const int hgt = heif_image_get_height(img, heif_channel_interleaved);
    const unsigned char *p = heif_image_get_plane_readonly(img, heif_channel_interleaved, &stride);

    /* optional scale-down to fit maxw x maxh */
    int ow = w, oh = hgt;
    unsigned char *scaled = NULL;
    if (maxw > 0 && maxh > 0 && (w > maxw || hgt > maxh)) {
        if ((long long)w * maxh > (long long)hgt * maxw) {   /* width limits */
            ow = maxw;
            oh = (int)((long long)hgt * maxw / w);
        } else {
            oh = maxh;
            ow = (int)((long long)w * maxh / hgt);
        }
        if (ow < 1) ow = 1;
        if (oh < 1) oh = 1;
        scaled = malloc((size_t)ow * oh * 3);
        if (!scaled) {
            ow = w; oh = hgt;   /* not enough memory: full size */
        } else {
            for (int y = 0; y < oh; y++) {
                int y0 = (int)((long long)y * hgt / oh), y1 = (int)((long long)(y + 1) * hgt / oh);
                if (y1 <= y0) y1 = y0 + 1;
                for (int x = 0; x < ow; x++) {
                    int x0 = (int)((long long)x * w / ow), x1 = (int)((long long)(x + 1) * w / ow);
                    if (x1 <= x0) x1 = x0 + 1;
                    unsigned long r = 0, g = 0, b = 0, n = (unsigned long)(x1 - x0) * (y1 - y0);
                    for (int sy = y0; sy < y1; sy++) {
                        const unsigned char *sp = p + (size_t)sy * stride + (size_t)x0 * 3;
                        for (int sx = x0; sx < x1; sx++, sp += 3) { r += sp[0]; g += sp[1]; b += sp[2]; }
                    }
                    unsigned char *dp = scaled + ((size_t)y * ow + x) * 3;
                    dp[0] = (unsigned char)((r + n / 2) / n);
                    dp[1] = (unsigned char)((g + n / 2) / n);
                    dp[2] = (unsigned char)((b + n / 2) / n);
                }
            }
        }
    }

    int rc = 0;
    FILE *f = fopen(argv[2], "wb");
    if (!f) {
        fprintf(stderr, "HEICDecode: cannot create %s\n", argv[2]);
        rc = 20;
    } else {
        fprintf(f, "P6\n%d %d\n255\n", ow, oh);
        for (int y = 0; y < oh && rc == 0; y++) {
            const unsigned char *row = scaled ? scaled + (size_t)y * ow * 3 : p + (size_t)y * stride;
            if (fwrite(row, 1, (size_t)ow * 3, f) != (size_t)ow * 3) {
                fprintf(stderr, "HEICDecode: write error (disk full?)\n");
                rc = 20;
            }
        }
        if (fclose(f) != 0 && rc == 0) {
            fprintf(stderr, "HEICDecode: write error (disk full?)\n");
            rc = 20;
        }
        if (rc)
            remove(argv[2]);
    }
    free(scaled);
    heif_image_release(img);
    heif_image_handle_release(h);
    heif_context_free(ctx);
    return rc;
}
