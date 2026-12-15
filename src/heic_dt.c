/*
 * heic.datatype - HEIC/HEIF picture datatype for AmigaOS 4.1
 * Copyright (C) 2026 Steven "Epsilon" Jeffery, together with Claude AI.
 * Licensed under the GNU Lesser General Public License version 3 or later (see COPYING.LESSER).
 *
 * A picture.datatype subclass. The picture is decoded by the helper program
 * HEICDecode (libheif + libde265, built with clib4), which writes a PPM file to
 * T:; this class reads it into the picture with PDTM_WRITEPIXELARRAY.
 * libheif is C++ built on clib4, which can't be used from inside a library, so
 * it runs in its own process.
 *
 * Settings (environment variables):
 *   HEICDecode/Path       full path of the helper (default SYS:Utilities/HEICDecode/HEICDecode)
 *   HEICDecode/FitScreen  1 = scale pictures bigger than the default public screen down to
 *                         fit it (for viewing in MultiView); unset or 0 = full size
 */
#include <exec/exec.h>
#include <exec/resident.h>
#include <exec/interfaces.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/screens.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/datatypes.h>
#include <proto/utility.h>

#define LIBNAME   "heic.datatype"
#define VERSION   53
#define REVISION  2
#define VSTRING   "heic.datatype 53.2 (15.12.2026)"
#define DEFAULT_HELPER "SYS:Utilities/HEICDecode/HEICDecode"

static const char verstag[] __attribute__((used)) = "$VER: " VSTRING " Steven \"Epsilon\" Jeffery, together with Claude AI";

struct HeicBase {
    struct Library lib;
    BPTR seglist;
    Class *cl;
};

struct HeicData {
    STRPTR name;    /* file name shown as the window title; freed in OM_DISPOSE */
};

struct ExecIFace       *IExec;
struct DOSIFace        *IDOS;
struct IntuitionIFace  *IIntuition;
struct UtilityIFace    *IUtility;
struct DataTypesIFace  *IDataTypes;
struct Library *DOSBase, *IntuitionBase, *UtilityBase, *DataTypesBase;
static struct Library *SuperClassBase;

/* the compiler may call these for structure copies */
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *a = d; const unsigned char *b = s; while (n--) *a++ = *b++; return d; }

int32 _start(void) { return RETURN_FAIL; }

/* ---------------------------------------------------------------- loading */

static int parse_int(const char *buf, int len, int *pos, uint32 *out)
{
    while (*pos < len && (buf[*pos] == ' ' || buf[*pos] == '\n' || buf[*pos] == '\r' || buf[*pos] == '\t'))
        (*pos)++;
    if (*pos >= len || buf[*pos] < '0' || buf[*pos] > '9')
        return 0;
    uint32 v = 0;
    while (*pos < len && buf[*pos] >= '0' && buf[*pos] <= '9') {
        v = v * 10 + (buf[*pos] - '0');
        (*pos)++;
    }
    *out = v;
    return 1;
}

static int32 load_picture(Class *cl, Object *obj)
{
    uint32 srctype = 0;
    BPTR fh = ZERO;
    struct BitMapHeader *bmh = NULL;

    IDataTypes->GetDTAttrs(obj, DTA_SourceType, &srctype, DTA_Handle, &fh, PDTA_BitMapHeader, &bmh, TAG_DONE);
    if (srctype != DTST_FILE || fh == ZERO || bmh == NULL)
        return ERROR_OBJECT_WRONG_TYPE;

    struct Process *me = (struct Process *)IExec->FindTask(NULL);
    if (me->pr_Task.tc_Node.ln_Type != NT_PROCESS)
        return ERROR_OBJECT_WRONG_TYPE;   /* SystemTags needs a process */

    char src[1024], helper[512], tmp[64], cmd[1700];
    if (!IDOS->NameFromFH(fh, src, sizeof(src)))
        return IDOS->IoErr();
    if (IDOS->GetVar("HEICDecode/Path", helper, sizeof(helper), GVF_GLOBAL_ONLY) <= 0)
        IUtility->Strlcpy(helper, DEFAULT_HELPER, sizeof(helper));
    {   /* helper not installed: say so, rather than "not of required type" */
        BPTR l = IDOS->Lock(helper, SHARED_LOCK);
        if (l == ZERO)
            return ERROR_OBJECT_NOT_FOUND;
        IDOS->UnLock(l);
    }
    IUtility->SNPrintf(tmp, sizeof(tmp), "T:heicdt.%08lx.ppm", (uint32)obj);
    /* optional: fit the default public screen, leaving room for the window frame */
    char fit[8];
    uint32 maxw = 0, maxh = 0;
    if (IDOS->GetVar("HEICDecode/FitScreen", fit, sizeof(fit), GVF_GLOBAL_ONLY) > 0 && fit[0] == '1') {
        struct Screen *scr = IIntuition->LockPubScreen(NULL);
        if (scr) {
            int32 sw = scr->Width - 40, sh = scr->Height - scr->BarHeight - 60;
            if (sw > 64 && sh > 64) { maxw = sw; maxh = sh; }
            IIntuition->UnlockPubScreen(NULL, scr);
        }
    }
    if (maxw)
        IUtility->SNPrintf(cmd, sizeof(cmd), "\"%s\" \"%s\" \"%s\" %lu %lu", helper, src, tmp, maxw, maxh);
    else
        IUtility->SNPrintf(cmd, sizeof(cmd), "\"%s\" \"%s\" \"%s\"", helper, src, tmp);

    BPTR nilin = IDOS->Open("NIL:", MODE_OLDFILE);
    BPTR nilout = IDOS->Open("NIL:", MODE_NEWFILE);
    int32 rc = IDOS->SystemTags(cmd,
                                SYS_Input, nilin,
                                SYS_Output, nilout,
                                SYS_Asynch, FALSE,
                                NP_StackSize, 1024 * 1024,
                                NP_Name, "HEICDecode",
                                TAG_DONE);
    /* SystemTags closes the streams it was given, unless it failed to start */
    if (rc == -1) {
        if (nilin) IDOS->Close(nilin);
        if (nilout) IDOS->Close(nilout);
        return ERROR_OBJECT_NOT_FOUND;    /* helper not installed */
    }
    if (rc != 0) {
        IDOS->Delete(tmp);
        return ERROR_OBJECT_WRONG_TYPE;   /* not a HEIC libheif can read */
    }

    int32 err = 0;
    BPTR in = IDOS->Open(tmp, MODE_OLDFILE);
    if (in == ZERO)
        return ERROR_OBJECT_WRONG_TYPE;

    char hdr[64];
    int32 got = IDOS->Read(in, hdr, sizeof(hdr));
    int pos = 2;
    uint32 w = 0, h = 0, maxval = 0;
    if (got < 8 || hdr[0] != 'P' || hdr[1] != '6' ||
        !parse_int(hdr, got, &pos, &w) || !parse_int(hdr, got, &pos, &h) ||
        !parse_int(hdr, got, &pos, &maxval) || maxval != 255 || pos >= got ||
        w == 0 || h == 0 || w > 65535 || h > 65535) {
        err = ERROR_OBJECT_WRONG_TYPE;
    }

    if (!err) {
        pos++;   /* the single whitespace after maxval */
        IDOS->ChangeFilePosition(in, pos, OFFSET_BEGINNING);

        bmh->bmh_Left = 0;
        bmh->bmh_Top = 0;
        bmh->bmh_Width = w;
        bmh->bmh_Height = h;
        bmh->bmh_Depth = 24;
        bmh->bmh_Masking = mskNone;
        bmh->bmh_Compression = cmpNone;
        bmh->bmh_Transparent = 0;
        bmh->bmh_XAspect = 1;
        bmh->bmh_YAspect = 1;
        bmh->bmh_PageWidth = w;
        bmh->bmh_PageHeight = h;

        IDataTypes->SetDTAttrs(obj, NULL, NULL,
                               DTA_NominalHoriz, w,
                               DTA_NominalVert, h,
                               PDTA_SourceMode, PMODE_V43,
                               TAG_DONE);

        const uint32 rowbytes = w * 3;
        uint32 rows = (256 * 1024) / rowbytes;
        if (rows < 1) rows = 1;
        if (rows > h) rows = h;
        uint8 *buf = IExec->AllocVecTags(rowbytes * rows, AVT_Type, MEMF_PRIVATE, TAG_DONE);
        if (!buf) {
            err = ERROR_NO_FREE_STORE;
        } else {
            for (uint32 y = 0; y < h && !err; y += rows) {
                uint32 n = (h - y < rows) ? h - y : rows;
                if (IDOS->Read(in, buf, rowbytes * n) != (int32)(rowbytes * n)) {
                    err = ERROR_OBJECT_WRONG_TYPE;
                    break;
                }
                struct pdtBlitPixelArray bpa;
                bpa.MethodID = PDTM_WRITEPIXELARRAY;
                bpa.pbpa_PixelData = buf;
                bpa.pbpa_PixelFormat = PBPAFMT_RGB;
                bpa.pbpa_PixelArrayMod = rowbytes;
                bpa.pbpa_Left = 0;
                bpa.pbpa_Top = y;
                bpa.pbpa_Width = w;
                bpa.pbpa_Height = n;
                if (!IIntuition->IDoSuperMethodA(cl, obj, (Msg)&bpa))
                    err = ERROR_NO_FREE_STORE;
            }
            IExec->FreeVec(buf);
        }
    }
    IDOS->Close(in);
    IDOS->Delete(tmp);

    if (!err) {
        struct HeicData *hd = INST_DATA(cl, obj);
        CONST_STRPTR fp = IDOS->FilePart(src);
        uint32 len = IUtility->Strlen(fp) + 1;
        hd->name = IExec->AllocVecTags(len, AVT_Type, MEMF_PRIVATE, TAG_DONE);
        if (hd->name) {
            IUtility->Strlcpy(hd->name, fp, len);
            IDataTypes->SetDTAttrs(obj, NULL, NULL, DTA_ObjName, hd->name, TAG_DONE);
        }
    }
    return err;
}

static uint32 dispatch(Class *cl, Object *o, Msg msg)
{
    if (msg->MethodID == OM_NEW) {
        Object *obj = (Object *)IIntuition->IDoSuperMethodA(cl, o, msg);
        if (obj) {
            int32 err = load_picture(cl, obj);
            if (err) {
                IIntuition->ICoerceMethod(cl, obj, OM_DISPOSE);
                obj = NULL;
                IDOS->SetIoErr(err);
            }
        }
        return (uint32)obj;
    }
    if (msg->MethodID == OM_DISPOSE) {
        STRPTR name = ((struct HeicData *)INST_DATA(cl, o))->name;
        uint32 rc = IIntuition->IDoSuperMethodA(cl, o, msg);
        if (name)
            IExec->FreeVec(name);
        return rc;
    }
    return IIntuition->IDoSuperMethodA(cl, o, msg);
}

/* ---------------------------------------------------------------- library */

static void close_libs(void)
{
    if (SuperClassBase) IExec->CloseLibrary(SuperClassBase);
    if (IDataTypes) IExec->DropInterface((struct Interface *)IDataTypes);
    if (DataTypesBase) IExec->CloseLibrary(DataTypesBase);
    if (IUtility) IExec->DropInterface((struct Interface *)IUtility);
    if (UtilityBase) IExec->CloseLibrary(UtilityBase);
    if (IIntuition) IExec->DropInterface((struct Interface *)IIntuition);
    if (IntuitionBase) IExec->CloseLibrary(IntuitionBase);
    if (IDOS) IExec->DropInterface((struct Interface *)IDOS);
    if (DOSBase) IExec->CloseLibrary(DOSBase);
    SuperClassBase = DataTypesBase = UtilityBase = IntuitionBase = DOSBase = NULL;
    IDataTypes = NULL; IUtility = NULL; IIntuition = NULL; IDOS = NULL;
}

static struct Library *libInit(struct Library *lib, BPTR seglist, struct ExecIFace *iexec)
{
    struct HeicBase *base = (struct HeicBase *)lib;
    IExec = iexec;
    base->lib.lib_Node.ln_Type = NT_LIBRARY;
    base->lib.lib_Node.ln_Pri = 0;
    base->lib.lib_Node.ln_Name = (char *)LIBNAME;
    base->lib.lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib.lib_Version = VERSION;
    base->lib.lib_Revision = REVISION;
    base->lib.lib_IdString = (char *)VSTRING;
    base->seglist = seglist;

    DOSBase = IExec->OpenLibrary("dos.library", 52);
    IntuitionBase = IExec->OpenLibrary("intuition.library", 52);
    UtilityBase = IExec->OpenLibrary("utility.library", 52);
    DataTypesBase = IExec->OpenLibrary("datatypes.library", 45);
    if (DOSBase) IDOS = (struct DOSIFace *)IExec->GetInterface(DOSBase, "main", 1, NULL);
    if (IntuitionBase) IIntuition = (struct IntuitionIFace *)IExec->GetInterface(IntuitionBase, "main", 1, NULL);
    if (UtilityBase) IUtility = (struct UtilityIFace *)IExec->GetInterface(UtilityBase, "main", 1, NULL);
    if (DataTypesBase) IDataTypes = (struct DataTypesIFace *)IExec->GetInterface(DataTypesBase, "main", 1, NULL);
    if (IDOS && IIntuition && IUtility && IDataTypes)
        SuperClassBase = IExec->OpenLibrary("datatypes/picture.datatype", 45);
    if (SuperClassBase) {
        base->cl = IIntuition->MakeClass((STRPTR)LIBNAME, (STRPTR)PICTUREDTCLASS, NULL, sizeof(struct HeicData), 0);
        if (base->cl) {
            base->cl->cl_Dispatcher.h_Entry = (HOOKFUNC)dispatch;
            base->cl->cl_UserData = (uint32)base;
            IIntuition->AddClass(base->cl);
            return lib;
        }
    }
    close_libs();
    IExec->DeleteLibrary(lib);
    return NULL;
}

static uint32 mgr_Obtain(struct LibraryManagerInterface *Self) { return ++Self->Data.RefCount; }
static uint32 mgr_Release(struct LibraryManagerInterface *Self) { return --Self->Data.RefCount; }

static BPTR libExpunge(struct LibraryManagerInterface *Self)
{
    struct HeicBase *base = (struct HeicBase *)Self->Data.LibBase;
    if (base->lib.lib_OpenCnt == 0) {
        if (base->cl) {
            IIntuition->RemoveClass(base->cl);
            if (!IIntuition->FreeClass(base->cl)) {
                IIntuition->AddClass(base->cl);   /* still has objects */
                base->lib.lib_Flags |= LIBF_DELEXP;
                return ZERO;
            }
            base->cl = NULL;
        }
        BPTR seg = base->seglist;
        close_libs();
        IExec->Remove(&base->lib.lib_Node);
        IExec->DeleteLibrary(&base->lib);
        return seg;
    }
    base->lib.lib_Flags |= LIBF_DELEXP;
    return ZERO;
}

static struct Library *libOpen(struct LibraryManagerInterface *Self, ULONG version)
{
    struct HeicBase *base = (struct HeicBase *)Self->Data.LibBase;
    base->lib.lib_OpenCnt++;
    base->lib.lib_Flags &= ~LIBF_DELEXP;
    return &base->lib;
}

static BPTR libClose(struct LibraryManagerInterface *Self)
{
    struct HeicBase *base = (struct HeicBase *)Self->Data.LibBase;
    base->lib.lib_OpenCnt--;
    if (base->lib.lib_OpenCnt == 0 && (base->lib.lib_Flags & LIBF_DELEXP))
        return libExpunge(Self);
    return ZERO;
}

/* main interface: Obtain, Release, Expunge, Clone, ObtainEngine */
static uint32 main_Obtain(struct Interface *Self) { return ++Self->Data.RefCount; }
static uint32 main_Release(struct Interface *Self) { return --Self->Data.RefCount; }
static Class *main_ObtainEngine(struct Interface *Self)
{
    return ((struct HeicBase *)Self->Data.LibBase)->cl;
}

static const APTR mgr_vectors[] = {
    (APTR)mgr_Obtain, (APTR)mgr_Release, NULL, NULL,
    (APTR)libOpen, (APTR)libClose, (APTR)libExpunge, NULL,
    (APTR)-1
};
static const struct TagItem mgr_tags[] = {
    { MIT_Name, (Tag)"__library" },
    { MIT_VectorTable, (Tag)mgr_vectors },
    { MIT_Version, 1 },
    { TAG_DONE, 0 }
};
static const APTR main_vectors[] = {
    (APTR)main_Obtain, (APTR)main_Release, NULL, NULL,
    (APTR)main_ObtainEngine,
    (APTR)-1
};
static const struct TagItem main_tags[] = {
    { MIT_Name, (Tag)"main" },
    { MIT_VectorTable, (Tag)main_vectors },
    { MIT_Version, 1 },
    { TAG_DONE, 0 }
};
static const uint32 lib_interfaces[] = { (uint32)mgr_tags, (uint32)main_tags, 0 };
static const struct TagItem lib_create_tags[] = {
    { CLT_DataSize, sizeof(struct HeicBase) },
    { CLT_InitFunc, (Tag)libInit },
    { CLT_Interfaces, (Tag)lib_interfaces },
    { TAG_DONE, 0 }
};

const struct Resident lib_res __attribute__((used)) = {
    RTC_MATCHWORD,
    (struct Resident *)&lib_res,
    (APTR)(&lib_res + 1),
    RTF_NATIVE | RTF_AUTOINIT,
    VERSION,
    NT_LIBRARY,
    0,
    (STRPTR)LIBNAME,
    (STRPTR)VSTRING,
    (APTR)lib_create_tags
};
