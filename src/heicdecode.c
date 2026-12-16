/*
 * HEICDecode - helper for heic.datatype (Epsilon's Photo Manager project)
 * Copyright (C) 2026 Steven "Epsilon" Jeffery, together with Claude AI.
 * Uses libheif (LGPL 3) and libde265 (LGPL 3).
 *
 * Usage: HEICDecode <in.heic> <out.ppm> [<max width> <max height>]
 * Decodes the primary image (rotation and mirroring applied) to 8-bit RGB and
 * writes it as a binary PPM. With a maximum size, a bigger picture is scaled
 * down to fit (aspect kept, each output pixel the average of its source area).
 * Return codes: 0 ok, 10 not readable, 20 error.
 * Errors are printed to stderr as "HEICDecode: ...".
 *
 * 1.2: speed.  The picture is taken from the decoder as YCbCr and scaled and
 * converted to RGB in one integer pass, computing only the output pixels
 * (libheif's own conversion made two full-size copies first).  When the
 * picture is shown at half size or less, the decoder's deblocking and SAO
 * filters are skipped: their effect is far below one output pixel.
 * Pictures that aren't 8-bit YCbCr still go through libheif's conversion.
 *
 * 1.3: the file is read into memory with one read. libheif read it in small pieces with
 * about 2000 seeks for one iPhone photo, which over USB (CrossDOS) cost 10 seconds and more.
 * With HEICDECODE_TIME set (setenv HEICDECODE_TIME 1) the time of each stage is printed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libheif/heif.h>
#include <sys/time.h>

static int timing;
static double t0;
static double now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0; }
static void stage(const char *what) { if (timing) { double t = now_ms(); fprintf(stderr, "HEICDecode: %-28s %6.0f ms\n", what, t - t0); t0 = t; } }
#ifdef __amigaos4__
#include <proto/exec.h>
#include <proto/dos.h>
#endif

static unsigned char *data;   /* the whole file */
static void free_data(void)
{
#ifdef __amigaos4__
    if (data) IExec->FreeVec(data);
#else
    free(data);
#endif
    data = NULL;
}

static const char ver[] __attribute__((used)) = "$VER: HEICDecode 1.3 (16.12.2026)";

extern int heif_epm_skip_loop_filters;   /* EPM patch in libheif's libde265 plugin */

static int fit(int w, int h, int maxw, int maxh, int *ow, int *oh)
{
    *ow = w; *oh = h;
    if (maxw <= 0 || maxh <= 0 || (w <= maxw && h <= maxh)) return 0;
    if ((long long)w * maxh > (long long)h * maxw) { *ow = maxw; *oh = (int)((long long)h * maxw / w); }
    else { *oh = maxh; *ow = (int)((long long)w * maxh / h); }
    if (*ow < 1) *ow = 1;
    if (*oh < 1) *oh = 1;
    return 1;
}

static int clamp8(long v) { return v < 0 ? 0 : v > 255 ? 255 : (int)v; }

/* YCbCr (any chroma subsampling, 8 bit) -> scaled RGB in one pass. Returns NULL if out of memory. */
static unsigned char *ycbcr_to_rgb(const struct heif_image *img, int w, int h, int ow, int oh)
{
    const enum heif_chroma chroma = heif_image_get_chroma_format(img);
    const int mono = chroma == heif_chroma_monochrome;
    const int sx = (chroma == heif_chroma_420 || chroma == heif_chroma_422) ? 1 : 0;
    const int sy = chroma == heif_chroma_420 ? 1 : 0;
    int ys = 0, cbs = 0, crs = 0;
    const unsigned char *Y = heif_image_get_plane_readonly(img, heif_channel_Y, &ys);
    const unsigned char *Cb = mono ? NULL : heif_image_get_plane_readonly(img, heif_channel_Cb, &cbs);
    const unsigned char *Cr = mono ? NULL : heif_image_get_plane_readonly(img, heif_channel_Cr, &crs);

    /* colour matrix and range: as libheif would use them for this image */
    double kr = 0.299, kb = 0.114;
    int full = 1;
    struct heif_color_profile_nclx *nclx = NULL;
    if (heif_image_get_nclx_color_profile(img, &nclx).code == heif_error_Ok && nclx) {
        switch (nclx->matrix_coefficients) {
        case heif_matrix_coefficients_ITU_R_BT_709_5: kr = 0.2126; kb = 0.0722; break;
        case heif_matrix_coefficients_ITU_R_BT_2020_2_non_constant_luminance: kr = 0.2627; kb = 0.0593; break;
        case heif_matrix_coefficients_SMPTE_240M: kr = 0.212; kb = 0.087; break;
        default: break;   /* BT.601 */
        }
        full = nclx->full_range_flag ? 1 : 0;
        heif_nclx_color_profile_free(nclx);
    }
    const double kg = 1.0 - kr - kb;
    const double ysc = full ? 1.0 : 255.0 / 219.0, csc = full ? 1.0 : 255.0 / 224.0;
    /* fixed point, 16 fractional bits */
    const long cY = (long)(ysc * 65536 + 0.5);
    const long cRCr = (long)(2 * (1 - kr) * csc * 65536 + 0.5);
    const long cBCb = (long)(2 * (1 - kb) * csc * 65536 + 0.5);
    const long cGCb = (long)(2 * kb * (1 - kb) / kg * csc * 65536 + 0.5);
    const long cGCr = (long)(2 * kr * (1 - kr) / kg * csc * 65536 + 0.5);
    const long yoff = full ? 0 : 16;

    unsigned char *out = malloc((size_t)ow * oh * 3);
    int *x0 = malloc(sizeof(int) * (ow + 1));
    unsigned long *sY = malloc(sizeof(unsigned long) * ow * 3), *sCb = sY + ow, *sCr = sY + 2 * ow;
    if (!out || !x0 || !sY) { free(out); free(x0); free(sY); return NULL; }
    for (int x = 0; x <= ow; x++) x0[x] = (int)((long long)x * w / ow);
    for (int x = 0; x < ow; x++) if (x0[x + 1] <= x0[x]) x0[x + 1] = x0[x] + 1;

    for (int oy = 0; oy < oh; oy++) {
        int y0 = (int)((long long)oy * h / oh), y1 = (int)((long long)(oy + 1) * h / oh);
        if (y1 <= y0) y1 = y0 + 1;
        memset(sY, 0, sizeof(unsigned long) * ow * 3);
        for (int yy = y0; yy < y1; yy++) {
            const unsigned char *yr = Y + (size_t)yy * ys;
            const unsigned char *cbr = mono ? NULL : Cb + (size_t)(yy >> sy) * cbs;
            const unsigned char *crr = mono ? NULL : Cr + (size_t)(yy >> sy) * crs;
            for (int ox = 0; ox < ow; ox++) {
                unsigned long a = 0, b = 0, c = 0;
                const int xa = x0[ox], xb = x0[ox + 1];
                for (int x = xa; x < xb; x++) a += yr[x];
                if (!mono)
                    for (int x = xa; x < xb; x++) { b += cbr[x >> sx]; c += crr[x >> sx]; }
                sY[ox] += a; sCb[ox] += b; sCr[ox] += c;
            }
        }
        unsigned char *dp = out + (size_t)oy * ow * 3;
        for (int ox = 0; ox < ow; ox++, dp += 3) {
            const unsigned long n = (unsigned long)(x0[ox + 1] - x0[ox]) * (y1 - y0);
            /* averages in 1/256 units, so the rounding happens once, at the end */
            const long yv = (long)((sY[ox] * 256 + n / 2) / n) - yoff * 256;
            const long cb = mono ? 0 : (long)((sCb[ox] * 256 + n / 2) / n) - 128 * 256;
            const long cr = mono ? 0 : (long)((sCr[ox] * 256 + n / 2) / n) - 128 * 256;
            const long long yy = (long long)yv * cY;
            dp[0] = clamp8((long)((yy + (long long)cr * cRCr + (1LL << 23)) >> 24));
            dp[1] = clamp8((long)((yy - (long long)cb * cGCb - (long long)cr * cGCr + (1LL << 23)) >> 24));
            dp[2] = clamp8((long)((yy + (long long)cb * cBCb + (1LL << 23)) >> 24));
        }
    }
    free(x0); free(sY);
    return out;
}

/* RGB interleaved (libheif conversion) -> scaled RGB; the 1.1 path, for other pictures */
static unsigned char *rgb_scale(const unsigned char *p, int stride, int w, int h, int ow, int oh)
{
    unsigned char *scaled = malloc((size_t)ow * oh * 3);
    if (!scaled) return NULL;
    for (int y = 0; y < oh; y++) {
        int y0 = (int)((long long)y * h / oh), y1 = (int)((long long)(y + 1) * h / oh);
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
    return scaled;
}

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

    /* the whole file in one read: libheif's own file reading seeks thousands of times */
    timing = getenv("HEICDECODE_TIME") != NULL;
    t0 = now_ms();
    long size = 0;
#ifdef __amigaos4__
    {
        /* AmigaDOS directly: clib4's fseek/ftell/fread gave wrong data on a FAT (CrossDOS)
           USB stick, and this is also the shortest path to the file system */
        BPTR fh = IDOS->Open(argv[1], MODE_OLDFILE);
        if (fh) {
            int64 sz = IDOS->GetFileSize(fh);
            if (sz > 0 && sz < 0x7fffffff) {
                size = (long)sz;
                /* shared memory: a big Read goes straight from the USB/disk driver into this
                   buffer (its own task), and with clib4's private malloc memory the data
                   never arrived (all zeros in QEMU) */
                data = IExec->AllocVecTags(size, AVT_Type, MEMF_SHARED, TAG_DONE);
                if (data) {
                    long got = 0;
                    while (got < size) {
                        /* 64 KB at a time: one Read of the whole file came back wrong from a
                           FAT USB stick (later parts written over the start of the buffer) */
                        long want = size - got > 65536 ? 65536 : size - got;
                        int32 n = IDOS->Read(fh, data + got, want);
                        if (n <= 0) break;
                        got += n;
                    }
                    if (got != size) { IExec->FreeVec(data); data = NULL; }
                }
            }
            IDOS->Close(fh);
        }
    }
#else
    {
        FILE *in = fopen(argv[1], "rb");
        if (in) {
            if (fseek(in, 0, SEEK_END) == 0 && (size = ftell(in)) > 0 && fseek(in, 0, SEEK_SET) == 0) {
                data = malloc(size);
                if (data && fread(data, 1, size, in) != (size_t)size) { free(data); data = NULL; }
            }
            fclose(in);
        }
    }
#endif
    if (!data) {
        fprintf(stderr, "HEICDecode: cannot read %s\n", argv[1]);
        heif_context_free(ctx);
        return 10;
    }
    stage("read file");
    struct heif_error e = heif_context_read_from_memory_without_copy(ctx, data, size, NULL);
    if (e.code) {
        fprintf(stderr, "HEICDecode: cannot read %s: %s\n", argv[1], e.message);
        heif_context_free(ctx);
        free_data();
        return 10;
    }
    struct heif_image_handle *h = NULL;
    e = heif_context_get_primary_image_handle(ctx, &h);
    if (e.code) {
        fprintf(stderr, "HEICDecode: no image in %s: %s\n", argv[1], e.message);
        heif_context_free(ctx);
        free_data();
        return 10;
    }

    /* output size, from the displayed size (rotation applied) */
    int ow, oh;
    const int iw = heif_image_handle_get_width(h), ih = heif_image_handle_get_height(h);
    fit(iw, ih, maxw, maxh, &ow, &oh);
    /* shown at half size or less: the loop filters' effect is invisible */
    heif_epm_skip_loop_filters = (ow * 2 <= iw && oh * 2 <= ih) ? 1 : 0;

    /* the picture as it is coded: YCbCr, 8 bit */
    struct heif_image *img = NULL;
    unsigned char *out = NULL;
    const unsigned char *p = NULL;
    int stride = 0, w = 0, hgt = 0;
    enum heif_colorspace pcs = heif_colorspace_undefined;
    enum heif_chroma pch = heif_chroma_undefined;
    if (heif_image_handle_get_preferred_decoding_colorspace(h, &pcs, &pch).code == 0 && pcs == heif_colorspace_YCbCr)
        e = heif_decode_image(h, &img, heif_colorspace_YCbCr, pch, NULL);
    stage("decode");
    if (img && e.code == 0 && heif_image_get_colorspace(img) == heif_colorspace_YCbCr
        && heif_image_get_bits_per_pixel_range(img, heif_channel_Y) == 8
        && (heif_image_get_chroma_format(img) == heif_chroma_monochrome
            || heif_image_get_bits_per_pixel_range(img, heif_channel_Cb) == 8)) {
        w = heif_image_get_width(img, heif_channel_Y);
        hgt = heif_image_get_height(img, heif_channel_Y);
        fit(w, hgt, maxw, maxh, &ow, &oh);
        out = ycbcr_to_rgb(img, w, hgt, ow, oh);
        if (!out) { fprintf(stderr, "HEICDecode: out of memory\n"); heif_image_release(img); heif_image_handle_release(h); heif_context_free(ctx); free_data(); return 20; }
    } else {
        /* anything else (10-bit, RGB, alpha...): let libheif convert it */
        if (img) heif_image_release(img);   /* decoded, but not 8-bit: rare */
        img = NULL;
        e = heif_decode_image(h, &img, heif_colorspace_RGB, heif_chroma_interleaved_RGB, NULL);
        if (e.code) {
            fprintf(stderr, "HEICDecode: cannot decode %s: %s\n", argv[1], e.message);
            heif_image_handle_release(h);
            heif_context_free(ctx);
            free_data();
            return 10;
        }
        w = heif_image_get_width(img, heif_channel_interleaved);
        hgt = heif_image_get_height(img, heif_channel_interleaved);
        p = heif_image_get_plane_readonly(img, heif_channel_interleaved, &stride);
        if (fit(w, hgt, maxw, maxh, &ow, &oh))
            out = rgb_scale(p, stride, w, hgt, ow, oh);   /* NULL: not enough memory, full size */
        if (!out) { ow = w; oh = hgt; }
    }

    stage("scale and convert");
    int rc = 0;
    FILE *f = fopen(argv[2], "wb");
    if (!f) {
        fprintf(stderr, "HEICDecode: cannot create %s\n", argv[2]);
        rc = 20;
    } else {
        fprintf(f, "P6\n%d %d\n255\n", ow, oh);
        if (out) {
            if (fwrite(out, 1, (size_t)ow * oh * 3, f) != (size_t)ow * oh * 3) {
                fprintf(stderr, "HEICDecode: write error (disk full?)\n");
                rc = 20;
            }
        } else {
            for (int y = 0; y < oh && rc == 0; y++)
                if (fwrite(p + (size_t)y * stride, 1, (size_t)ow * 3, f) != (size_t)ow * 3) {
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
    stage("write picture");
    free(out);
    heif_image_release(img);
    heif_image_handle_release(h);
    heif_context_free(ctx);
    free_data();   /* after the context: it read from this memory */
    return rc;
}
