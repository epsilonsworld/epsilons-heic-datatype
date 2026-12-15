/*
 * DefIconsHEIC - adds (or removes) a "heic" file type to a DefIcons.prefs file, under
 * the "picture" group, so Workbench gives HEIC/HEIF photos a picture icon that opens
 * them in MultiView (icon: ENVARC:Sys/def_heic.info, else def_picture.info).
 * Copyright (C) 2026 Steven "Epsilon" Jeffery, together with Claude AI. GNU LGPL 3 or later.
 *
 * Usage: DefIconsHEIC FILE/A,REMOVE/S
 * Return codes: 0 done (or nothing to do), 10 file not in the expected format, 20 error.
 * The file is a hunk file holding one HUNK_DATA with the DefIcons type tree; the entry
 * is 44 bytes (a multiple of 4), so the hunk padding is unchanged.
 */
#include <exec/exec.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>

static const char ver[] __attribute__((used)) = "$VER: DefIconsHEIC 1.0 (15.12.2026)";

struct ExecIFace *IExec;
struct DOSIFace *IDOS;
struct Library *DOSBase;

/* "heic": MATCH at offset 4 "ftypheic" OR "ftypheix" OR "ftypmif1", end of actions */
static const uint8 entry[44] = {
    'h','e','i','c',0,
    0x01, 0x00,0x04, 0x08, 'f','t','y','p','h','e','i','c',
    0x07,
    0x01, 0x00,0x04, 0x08, 'f','t','y','p','h','e','i','x',
    0x07,
    0x01, 0x00,0x04, 0x08, 'f','t','y','p','m','i','f','1',
    0x00
};
/* the "picture" group: name, MACROCLASS (0x14), end of actions, children follow (0x01) */
static const uint8 anchor[] = { 'p','i','c','t','u','r','e',0, 0x14, 0x00, 0x01 };

static int32 find(const uint8 *buf, uint32 len, const uint8 *pat, uint32 plen)
{
    for (uint32 i = 0; i + plen <= len; i++) {
        uint32 k = 0;
        while (k < plen && buf[i + k] == pat[k]) k++;
        if (k == plen) return (int32)i;
    }
    return -1;
}

static uint32 rd32(const uint8 *p) { return ((uint32)p[0] << 24) | ((uint32)p[1] << 16) | ((uint32)p[2] << 8) | p[3]; }
static void wr32(uint8 *p, uint32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static int32 run(CONST_STRPTR file, BOOL remove)
{
    BPTR fh = IDOS->Open(file, MODE_OLDFILE);
    if (!fh) { IDOS->Printf("DefIconsHEIC: can't open %s\n", file); return RETURN_ERROR; }
    int64 size = IDOS->GetFileSize(fh);
    if (size < 32 || size > 1024 * 1024) { IDOS->Close(fh); IDOS->Printf("DefIconsHEIC: %s: unexpected size\n", file); return RETURN_ERROR; }
    uint8 *buf = IExec->AllocVecTags((uint32)size + sizeof(entry), AVT_Type, MEMF_PRIVATE, TAG_DONE);
    if (!buf) { IDOS->Close(fh); return RETURN_FAIL; }
    int32 got = IDOS->Read(fh, buf, (int32)size);
    IDOS->Close(fh);
    uint32 len = (uint32)size;
    int32 rc = RETURN_ERROR;

    /* HUNK_HEADER, no names, one hunk, then HUNK_DATA */
    if (got != (int32)size || rd32(buf) != 0x3f3 || rd32(buf + 4) != 0 || rd32(buf + 8) != 1 ||
        rd32(buf + 24) != 0x3ea || (rd32(buf + 20) & 0x3fffffff) != rd32(buf + 28)) {
        IDOS->Printf("DefIconsHEIC: %s is not a DefIcons.prefs file I know\n", file);
        goto out;
    }
    const uint32 dstart = 32, dlen = rd32(buf + 28) * 4;
    if (dstart + dlen > len) { IDOS->Printf("DefIconsHEIC: %s is damaged\n", file); goto out; }

    int32 at = find(buf + dstart, dlen, entry, sizeof(entry));
    if (remove) {
        if (at < 0) { rc = RETURN_OK; goto out; }   /* not there: nothing to do */
        uint32 p = dstart + at;
        IExec->CopyMem(buf + p + sizeof(entry), buf + p, len - p - sizeof(entry));
        len -= sizeof(entry);
    } else {
        if (at >= 0) { IDOS->Printf("DefIconsHEIC: %s already knows HEIC\n", file); rc = RETURN_OK; goto out; }
        int32 a = find(buf + dstart, dlen, anchor, sizeof(anchor));
        if (a < 0) { IDOS->Printf("DefIconsHEIC: no picture group in %s\n", file); rc = RETURN_ERROR; goto out; }
        uint32 p = dstart + a + sizeof(anchor);
        for (uint32 i = len; i > p; i--)          /* make room (overlapping move) */
            buf[i - 1 + sizeof(entry)] = buf[i - 1];
        IExec->CopyMem((APTR)entry, buf + p, sizeof(entry));
        len += sizeof(entry);
    }
    {
        const uint32 longs = rd32(buf + 28) + (remove ? -(int32)(sizeof(entry) / 4) : (int32)(sizeof(entry) / 4));
        wr32(buf + 20, (rd32(buf + 20) & 0xc0000000) | longs);
        wr32(buf + 28, longs);
    }
    fh = IDOS->Open(file, MODE_NEWFILE);
    if (!fh) { IDOS->Printf("DefIconsHEIC: can't write %s\n", file); goto out; }
    if (IDOS->Write(fh, buf, len) != (int32)len) {
        IDOS->Printf("DefIconsHEIC: write error on %s\n", file);
        IDOS->Close(fh);
        goto out;
    }
    IDOS->Close(fh);
    IDOS->Printf("DefIconsHEIC: %s %s\n", file, remove ? "no longer lists HEIC" : "now lists HEIC under picture");
    rc = RETURN_OK;
out:
    IExec->FreeVec(buf);
    return rc;
}

int32 _start(STRPTR args, int32 arglen, struct ExecBase *sysbase)
{
    IExec = (struct ExecIFace *)sysbase->MainInterface;
    DOSBase = IExec->OpenLibrary("dos.library", 52);
    if (!DOSBase) return RETURN_FAIL;
    IDOS = (struct DOSIFace *)IExec->GetInterface(DOSBase, "main", 1, NULL);
    if (!IDOS) { IExec->CloseLibrary(DOSBase); return RETURN_FAIL; }
    int32 rc = RETURN_FAIL;
    int32 argv[2] = { 0, 0 };
    struct RDArgs *rda = IDOS->ReadArgs("FILE/A,REMOVE/S", argv, NULL);
    if (rda) {
        rc = run((CONST_STRPTR)argv[0], argv[1] != 0);
        IDOS->FreeArgs(rda);
    } else {
        IDOS->PrintFault(IDOS->IoErr(), "DefIconsHEIC");
    }
    IExec->DropInterface((struct Interface *)IDOS);
    IExec->CloseLibrary(DOSBase);
    return rc;
}
