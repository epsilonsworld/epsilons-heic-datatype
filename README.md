# heic.datatype for AmigaOS 4.1

A picture datatype for **HEIC/HEIF photos** (iPhones and other phones) on AmigaOS 4.1 Final
Edition, so MultiView and any other program that uses picture datatypes can show them.

By Steven "Epsilon" Jeffery ([epsilonsworld.com](https://epsilonsworld.com)), together with
Claude AI. Binaries:
[downloads.epsilonsworld.com](https://downloads.epsilonsworld.com).

## How it works

- `heic.datatype` is a small `picture.datatype` subclass in plain C, with no C library, so the
  same file runs on PowerPC machines with an FPU (X1000, X5000, Sam460) and on the A1222.
- It runs the helper **HEICDecode**, which decodes the photo with
  [libheif](https://github.com/strukturag/libheif) and
  [libde265](https://github.com/strukturag/libde265) and writes a PPM file to `T:`; the datatype
  reads it into the picture and deletes it. libheif is C++ built on clib4, which can't be used
  from inside a shared library, so it runs in its own process. The A1222 gets an SPE build of
  the helper.
- Files are recognised by their contents (`ftyp` brand `heic`, `heix` or `mif1`), not their name.
- Rotation and mirroring stored in the photo are applied. Only the main picture is shown, in
  8-bit colour.

## Installing

The release archive has an Installer script (`installer/Install`) for the standard AmigaOS
Installer. It detects the CPU (`src/cpucheck.c`: an A1222 reports CPU model `P10XX`) and
preselects the FPU or SPE decoder, lets the user change that choice, asks about fitting
photos to the screen, and copies everything. It also adds a `heic` file type to
`ENVARC:Sys/DefIcons.prefs` under `picture` (`src/deficonsheic.c`, after a backup) and copies the
system's own `def_jpeg.info` to `def_heic.info`, so HEIC files get a picture icon that opens
them in MultiView. Choosing "Remove" undoes all of it.

Release layout: `Install`, `Install.info`, `ReadMe`, and `Files/` holding `Classes/DataTypes/heic.datatype`,
`Devs/DataTypes/HEIC|HEIX|HEIF`, `PowerPC/HEICDecode/` and `A1222/HEICDecode/` (each with its
`Libs/clib4epm[spe].library`), `CPUCheck` and `DefIconsHEIC`.

## Settings

Environment variables (use `setenv SAVE` to keep them):

| Variable | Meaning |
| --- | --- |
| `HEICDecode/FitScreen` | `1` = photos bigger than the Workbench screen are scaled down to fit a window on it (box filter). Unset or `0` = full size. |
| `HEICDecode/Path` | Full path of the helper. Default `SYS:Utilities/HEICDecode/HEICDecode`. |

## Building

Cross-compiled on Linux; see `build.sh`. libheif 1.17.6 needs the patch in `patches/` to read photos
from recent iPhones, and the helper links its own copy of clib4 (`clib4epm.library`, or
`clib4epmspe.library` on the A1222) through a GCC specs file. The libheif and clib4 patches are
in `patches/`; the library build script (`buildlibs.sh` here) and an example specs file are also in
[epsilonsworld/amiga-qt6](https://github.com/epsilonsworld/amiga-qt6/tree/epsilonsworld/epsilonsworld/epm).

For the A1222, clib4 is built with `SPE=yes` and must be compiled with
`-fno-shrink-wrap -fno-shrink-wrap-separate -ffixed-r11`. clib4's SPE build step (`PatchForSPE`)
rewrites each function's start-up code using register r11, which is only safe when GCC never
keeps a value in r11 there. Without these options the 64-bit divide, `log10f`, `log2f` and
`fputc` came out miscompiled.

## Licence

heic.datatype and HEICDecode are licensed under the GNU Lesser General Public License version 3
or later (`COPYING.LESSER`, which builds on the GNU GPL in `COPYING`). HEICDecode includes
libheif and libde265 (GNU LGPL 3) and clib4 (BSD licence).
