/*
 * CPUCheck - tells the heic.datatype installer which helper to install.
 * Copyright (C) 2026 Steven "Epsilon" Jeffery, together with Claude AI. GNU LGPL 3 or later.
 *
 * Prints the CPU model and sets the global variable HEICCPUType to "spe" on an e500
 * CPU with SPE instead of a classic FPU (AmigaOne A1222, P1022 = CPUTYPE_P10XX), or
 * "classic" on everything else. Always returns 0. TESTSPE pretends to be an A1222.
 */
#include <exec/exec.h>
#include <exec/exectags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/rdargs.h>
#include <dos/var.h>

static const char ver[] __attribute__((used)) = "$VER: CPUCheck 1.0 (15.12.2026)";

struct ExecIFace *IExec;
struct DOSIFace *IDOS;
struct Library *DOSBase;

static int has(CONST_STRPTR s, CONST_STRPTR sub)
{
    for (; *s; s++) {
        CONST_STRPTR a = s, b = sub;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}

/* no C library: AmigaOS 4 program entry point */
int32 _start(STRPTR args, int32 arglen, struct ExecBase *sysbase)
{
    IExec = (struct ExecIFace *)sysbase->MainInterface;
    DOSBase = IExec->OpenLibrary("dos.library", 52);
    if (!DOSBase) return RETURN_FAIL;
    IDOS = (struct DOSIFace *)IExec->GetInterface(DOSBase, "main", 1, NULL);
    if (!IDOS) { IExec->CloseLibrary(DOSBase); return RETURN_FAIL; }

    int32 argv[1] = { 0 };
    struct RDArgs *rda = IDOS->ReadArgs("TESTSPE/S", argv, NULL);
    const int testspe = rda && argv[0];
    if (rda) IDOS->FreeArgs(rda);
    uint32 model = 0;
    CONST_STRPTR name = NULL;
    IExec->GetCPUInfoTags(GCIT_Model, &model, GCIT_ModelString, &name, TAG_DONE);
    const int spe = testspe || (model == CPUTYPE_P10XX) ||
                    (name && (has(name, "P10") || has(name, "e500")));
    IDOS->Printf("CPU: %s (model %lu) - %s\n", name ? name : "unknown", model,
                 spe ? "SPE (A1222)" : "classic PowerPC FPU");
    IDOS->SetVar("HEICCPUType", spe ? "spe" : "classic", -1, GVF_GLOBAL_ONLY);
    IExec->DropInterface((struct Interface *)IDOS);
    IExec->CloseLibrary(DOSBase);
    return RETURN_OK;
}
