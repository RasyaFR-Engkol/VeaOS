/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : image.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Image Manager
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <userapi.h>
#include <gdiapi.h>
#include <psdk/bmp.h>
#include <psdk/kernelapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file image.c
 * --------------------------------------------------------------------- */

HANDLE
WINAPI
LoadImageA(
    IN HINSTANCE hInst,
    IN PSTR      name,
    IN UINT      type,
    IN INT       cx,
    IN INT       cy,
    IN UINT      fuLoad
)
{
    UNREFERENCED_PARAMETER(hInst);
    UNREFERENCED_PARAMETER(cx);
    UNREFERENCED_PARAMETER(cy);

    if (type != IMAGE_BITMAP || !(fuLoad & LR_LOADFROMFILE) || !name || name[0] == '\0')
    {
        DPRINT("[USERAPI/IMG] LoadImageA invalid param: type=%u fuLoad=0x%X name=%p\n",
               type, fuLoad, name);
        return NULL;
    }

    /* Normalisasi path jika belum diawali '/' (misal "D1P1:/..." -> "/D1P1:/...") */
    CHAR NormPath[MAX_PATH];
    if (name[0] != '/')
    {
        NormPath[0] = '/';
        ULONG i = 0;
        while (i < (MAX_PATH - 2) && name[i] != '\0')
        {
            NormPath[i + 1] = name[i];
            i++;
        }
        NormPath[i + 1] = '\0';
        name = NormPath;
    }

    DPRINT("[USERAPI/IMG] LoadImageA opening '%s'\n", name);

    HANDLE hFile = CreateFileA(
        name,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE || hFile == NULL)
    {
        DPRINT("[USERAPI/IMG] LoadImageA CreateFileA failed for '%s'\n", name);
        return NULL;
    }

    ULONG FileSize = GetFileSize(hFile, NULL);
    DPRINT("[USERAPI/IMG] LoadImageA hFile=%p FileSize=%lu\n", hFile, FileSize);

    if (FileSize == INVALID_FILE_SIZE ||
        FileSize < sizeof(VEA_BMP_FILE_HEADER) + sizeof(VEA_BMP_INFO_HEADER) ||
        FileSize > 16 * 1024 * 1024)
    {
        DPRINT("[USERAPI/IMG] LoadImageA invalid FileSize=%lu\n", FileSize);
        CloseHandle(hFile);
        return NULL;
    }

    PVOID Heap = RtlGetProcessHeap();
    PUCHAR FileBuf = (PUCHAR)RtlAllocateHeap(Heap, 0, FileSize);
    if (!FileBuf)
    {
        DPRINT("[USERAPI/IMG] LoadImageA RtlAllocateHeap FileBuf failed (%lu bytes)\n", FileSize);
        CloseHandle(hFile);
        return NULL;
    }

    ULONG BytesRead = 0;
    BOOL ReadOk = ReadFile(hFile, FileBuf, FileSize, &BytesRead, NULL);
    CloseHandle(hFile);

    DPRINT("[USERAPI/IMG] LoadImageA ReadFile ok=%d BytesRead=%lu/%lu\n",
           ReadOk, BytesRead, FileSize);

    if (!ReadOk || BytesRead < FileSize)
    {
        RtlFreeHeap(Heap, 0, FileBuf);
        return NULL;
    }

    PVEA_BMP_FILE_HEADER Bmf = (PVEA_BMP_FILE_HEADER)FileBuf;
    PVEA_BMP_INFO_HEADER Bmi = (PVEA_BMP_INFO_HEADER)(FileBuf + sizeof(VEA_BMP_FILE_HEADER));

    DPRINT("[USERAPI/IMG] BMP Magic=0x%04X OffBits=%lu W=%ld H=%ld Bpp=%u Comp=%lu\n",
           Bmf->bfType, Bmf->bfOffBits, Bmi->biWidth, Bmi->biHeight,
           Bmi->biBitCount, Bmi->biCompression);

    /* Validasi magic 'BM', uncompressed (BI_RGB = 0), serta kedalaman 24-bit / 32-bit */
    if (Bmf->bfType != 0x4D42 || Bmi->biCompression != 0 ||
        (Bmi->biBitCount != 24 && Bmi->biBitCount != 32))
    {
        DPRINT("[USERAPI/IMG] LoadImageA unsupported BMP format\n");
        RtlFreeHeap(Heap, 0, FileBuf);
        return NULL;
    }

    LONG Width     = Bmi->biWidth;
    BOOL BottomUp  = (Bmi->biHeight > 0);
    LONG Height    = BottomUp ? Bmi->biHeight : -Bmi->biHeight;

    if (Width <= 0 || Height <= 0 || Width > 1920 || Height > 1080)
    {
        DPRINT("[USERAPI/IMG] LoadImageA invalid dimensions %ldx%ld\n", Width, Height);
        RtlFreeHeap(Heap, 0, FileBuf);
        return NULL;
    }

    ULONG BytesPerPixel = Bmi->biBitCount / 8;
    ULONG SrcStride     = ((ULONG)Width * BytesPerPixel + 3) & ~3UL;
    SIZE_T NeededBytes  = (SIZE_T)Bmf->bfOffBits + (SIZE_T)SrcStride * (SIZE_T)Height;

    if (NeededBytes > FileSize)
    {
        DPRINT("[USERAPI/IMG] LoadImageA truncated BMP: Needed=%lu FileSize=%lu\n",
               (ULONG)NeededBytes, FileSize);
        RtlFreeHeap(Heap, 0, FileBuf);
        return NULL;
    }

    SIZE_T DstBytes = (SIZE_T)Width * (SIZE_T)Height * sizeof(ULONG);
    PULONG ArgbPixels = (PULONG)RtlAllocateHeap(Heap, 0, DstBytes);
    if (!ArgbPixels)
    {
        DPRINT("[USERAPI/IMG] LoadImageA RtlAllocateHeap ArgbPixels failed (%lu bytes)\n",
               (ULONG)DstBytes);
        RtlFreeHeap(Heap, 0, FileBuf);
        return NULL;
    }

    PUCHAR SrcBase = FileBuf + Bmf->bfOffBits;

    for (LONG y = 0; y < Height; y++)
    {
        LONG DstY = BottomUp ? (Height - 1 - y) : y;
        PUCHAR SrcRow = SrcBase + (SIZE_T)y * SrcStride;
        PULONG DstRow = ArgbPixels + (SIZE_T)DstY * (SIZE_T)Width;

        for (LONG x = 0; x < Width; x++)
        {
            PUCHAR Px = SrcRow + (SIZE_T)x * BytesPerPixel;
            ULONG B = Px[0];
            ULONG G = Px[1];
            ULONG R = Px[2];
            DstRow[x] = 0xFF000000UL | (R << 16) | (G << 8) | B;
        }
    }

    RtlFreeHeap(Heap, 0, FileBuf);

    HBITMAP hBmp = CreateBitmap(Width, Height, 1, 32, ArgbPixels);
    RtlFreeHeap(Heap, 0, ArgbPixels);

    DPRINT("[USERAPI/IMG] LoadImageA CreateBitmap -> hBmp=%p (%ldx%ld)\n",
           hBmp, Width, Height);

    return (HANDLE)hBmp;
}

/* EOF */