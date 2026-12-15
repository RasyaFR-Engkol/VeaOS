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
#include "userapi_priv.h"

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file image.c
 * --------------------------------------------------------------------- */

#pragma pack(push, 1)
typedef struct _VEA_ICON_GROUP_HEADER {
    USHORT Reserved;
    USHORT Type;
    USHORT Count;
} VEA_ICON_GROUP_HEADER, *PVEA_ICON_GROUP_HEADER;

typedef struct _VEA_ICON_GROUP_ENTRY {
    UCHAR  Width;
    UCHAR  Height;
    UCHAR  ColorCount;
    UCHAR  Reserved;
    USHORT Planes;
    USHORT BitCount;
    ULONG  BytesInResource;
    USHORT ResourceId;
} VEA_ICON_GROUP_ENTRY, *PVEA_ICON_GROUP_ENTRY;

typedef struct _VEA_ICO_FILE_HEADER {
    USHORT Reserved;
    USHORT Type;
    USHORT Count;
} VEA_ICO_FILE_HEADER, *PVEA_ICO_FILE_HEADER;

typedef struct _VEA_ICO_FILE_ENTRY {
    UCHAR  Width;
    UCHAR  Height;
    UCHAR  ColorCount;
    UCHAR  Reserved;
    USHORT Planes;
    USHORT BitCount;
    ULONG  BytesInResource;
    ULONG  ImageOffset;
} VEA_ICO_FILE_ENTRY, *PVEA_ICO_FILE_ENTRY;

typedef struct _VEA_ICON_DIB_HEADER {
    ULONG  HeaderSize;
    LONG   Width;
    LONG   Height;
    USHORT Planes;
    USHORT BitCount;
    ULONG  Compression;
    ULONG  SizeImage;
    LONG   XPelsPerMeter;
    LONG   YPelsPerMeter;
    ULONG  ColorsUsed;
    ULONG  ColorsImportant;
} VEA_ICON_DIB_HEADER, *PVEA_ICON_DIB_HEADER;
#pragma pack(pop)

static HICON
UserpCreateIconFromDib(
    IN HINSTANCE   hInstance,
    IN CONST UCHAR *DibData,
    IN ULONG        DibSize
)
{
    if (!DibData || DibSize < sizeof(VEA_ICON_DIB_HEADER))
    {
        return NULL;
    }

    CONST VEA_ICON_DIB_HEADER *Header = (CONST VEA_ICON_DIB_HEADER *)DibData;
    if (Header->HeaderSize < sizeof(VEA_ICON_DIB_HEADER) ||
        Header->HeaderSize > DibSize ||
        Header->Width <= 0 ||
        Header->Height <= 0 ||
        (Header->Height & 1) != 0 ||
        Header->Planes != 1 ||
        Header->Compression != 0 ||
        (Header->BitCount != 1 && Header->BitCount != 24 && Header->BitCount != 32))
    {
        return NULL;
    }

    ULONG Width = (ULONG)Header->Width;
    ULONG Height = (ULONG)Header->Height / 2;
    if (Width > MAX_CURSOR_DIM || Height > MAX_CURSOR_DIM)
    {
        return NULL;
    }

    ULONG PaletteEntries = 0;
    if (Header->BitCount <= 8)
    {
        PaletteEntries = Header->ColorsUsed
            ? Header->ColorsUsed
            : (1UL << Header->BitCount);
        if (PaletteEntries > 256)
        {
            return NULL;
        }
    }

    SIZE_T PixelOffset = (SIZE_T)Header->HeaderSize +
                         (SIZE_T)PaletteEntries * sizeof(ULONG);
    ULONG XorStride = ((Width * Header->BitCount + 31) / 32) * 4;
    ULONG AndStride = ((Width + 31) / 32) * 4;
    SIZE_T XorSize = (SIZE_T)XorStride * Height;
    SIZE_T AndSize = (SIZE_T)AndStride * Height;
    if (PixelOffset > DibSize ||
        XorSize > DibSize - PixelOffset ||
        AndSize > DibSize - PixelOffset - XorSize)
    {
        return NULL;
    }

    CONST BYTE *XorBits = DibData + PixelOffset;
    CONST BYTE *AndBits = XorBits + XorSize;
    return VeaUserCreateIcon(
        hInstance,
        (INT)Width,
        (INT)Height,
        (BYTE)Header->Planes,
        (BYTE)Header->BitCount,
        AndBits,
        XorBits
    );
}

static HICON
UserpCreateIconFromGroupResource(
    IN HINSTANCE                    hInstance,
    IN CONST RESOURCE_DATA_ENTRY   *GroupResource,
    IN INT                          cx,
    IN INT                          cy
)
{
    CONST UCHAR *GroupData = (CONST UCHAR *)UserLockResource(hInstance, GroupResource);
    ULONG GroupSize = UserSizeofResource(hInstance, GroupResource);
    if (!GroupData || GroupSize < sizeof(VEA_ICON_GROUP_HEADER))
    {
        return NULL;
    }

    CONST VEA_ICON_GROUP_HEADER *Group = (CONST VEA_ICON_GROUP_HEADER *)GroupData;
    SIZE_T EntriesSize = (SIZE_T)Group->Count * sizeof(VEA_ICON_GROUP_ENTRY);
    if (Group->Reserved != 0 || Group->Type != IMAGE_ICON || Group->Count == 0 ||
        EntriesSize > GroupSize - sizeof(*Group))
    {
        return NULL;
    }

    CONST VEA_ICON_GROUP_ENTRY *Entries =
        (CONST VEA_ICON_GROUP_ENTRY *)(Group + 1);
    ULONG TargetWidth = (cx > 0) ? (ULONG)cx : 32;
    ULONG TargetHeight = (cy > 0) ? (ULONG)cy : 32;
    ULONG BestIndex = 0;
    ULONG BestScore = (ULONG)-1;

    for (ULONG i = 0; i < Group->Count; i++)
    {
        ULONG Width = Entries[i].Width ? Entries[i].Width : 256;
        ULONG Height = Entries[i].Height ? Entries[i].Height : 256;
        ULONG WidthScore = (Width > TargetWidth) ? Width - TargetWidth : TargetWidth - Width;
        ULONG HeightScore = (Height > TargetHeight) ? Height - TargetHeight : TargetHeight - Height;
        ULONG Score = WidthScore + HeightScore;
        if (Score < BestScore)
        {
            BestScore = Score;
            BestIndex = i;
        }
    }

    CONST VEA_ICON_GROUP_ENTRY *Selected = &Entries[BestIndex];
    CONST RESOURCE_DATA_ENTRY *IconResource = UserFindResourceEx(
        hInstance,
        MAKEINTRESOURCE(RT_ICON),
        MAKEINTRESOURCE(Selected->ResourceId),
        LANG_NEUTRAL
    );
    if (!IconResource || UserSizeofResource(hInstance, IconResource) < Selected->BytesInResource)
    {
        return NULL;
    }

    return UserpCreateIconFromDib(
        hInstance,
        (CONST UCHAR *)UserLockResource(hInstance, IconResource),
        Selected->BytesInResource
    );
}

static BOOLEAN
UserpReadImageFile(
    IN  PSTR   Name,
    OUT PUCHAR *OutFileData,
    OUT PULONG  OutFileSize
)
{
    CHAR NormPath[MAX_PATH];
    if (Name[0] != '/')
    {
        ULONG i = 0;
        NormPath[0] = '/';
        while (i < MAX_PATH - 2 && Name[i] != '\0')
        {
            NormPath[i + 1] = Name[i];
            i++;
        }
        NormPath[i + 1] = '\0';
        Name = NormPath;
    }

    HANDLE hFile = CreateFileA(
        Name,
        VEA_GENERIC_READ,
        FILE_SHARE_READ,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE || hFile == NULL)
    {
        DPRINT("[USERAPI/IMG] Unable to open image '%s'\n", Name);
        return FALSE;
    }

    ULONG FileSize = GetFileSize(hFile, NULL);
    if (FileSize == INVALID_FILE_SIZE || FileSize == 0 || FileSize > 16 * 1024 * 1024)
    {
        CloseHandle(hFile);
        return FALSE;
    }

    PVOID Heap = RtlGetProcessHeap();
    PUCHAR FileData = (PUCHAR)RtlAllocateHeap(Heap, 0, FileSize);
    if (!FileData)
    {
        CloseHandle(hFile);
        return FALSE;
    }

    ULONG BytesRead = 0;
    BOOL ReadOk = ReadFile(hFile, FileData, FileSize, &BytesRead, NULL);
    CloseHandle(hFile);
    if (!ReadOk || BytesRead != FileSize)
    {
        RtlFreeHeap(Heap, 0, FileData);
        return FALSE;
    }

    *OutFileData = FileData;
    *OutFileSize = FileSize;
    return TRUE;
}

static HICON
UserpLoadIconFromFile(
    IN PSTR Name,
    IN INT  cx,
    IN INT  cy
)
{
    PUCHAR FileData;
    ULONG FileSize;
    if (!UserpReadImageFile(Name, &FileData, &FileSize))
    {
        return NULL;
    }

    HICON hIcon = NULL;
    if (FileSize >= sizeof(VEA_ICO_FILE_HEADER))
    {
        CONST VEA_ICO_FILE_HEADER *Header = (CONST VEA_ICO_FILE_HEADER *)FileData;
        SIZE_T EntriesSize = (SIZE_T)Header->Count * sizeof(VEA_ICO_FILE_ENTRY);
        if (Header->Reserved == 0 && Header->Type == IMAGE_ICON && Header->Count > 0 &&
            EntriesSize <= FileSize - sizeof(*Header))
        {
            CONST VEA_ICO_FILE_ENTRY *Entries =
                (CONST VEA_ICO_FILE_ENTRY *)(Header + 1);
            ULONG TargetWidth = (cx > 0) ? (ULONG)cx : 32;
            ULONG TargetHeight = (cy > 0) ? (ULONG)cy : 32;
            ULONG BestIndex = 0;
            ULONG BestScore = (ULONG)-1;
            for (ULONG i = 0; i < Header->Count; i++)
            {
                ULONG Width = Entries[i].Width ? Entries[i].Width : 256;
                ULONG Height = Entries[i].Height ? Entries[i].Height : 256;
                ULONG WidthScore = (Width > TargetWidth) ? Width - TargetWidth : TargetWidth - Width;
                ULONG HeightScore = (Height > TargetHeight) ? Height - TargetHeight : TargetHeight - Height;
                ULONG Score = WidthScore + HeightScore;
                if (Score < BestScore)
                {
                    BestScore = Score;
                    BestIndex = i;
                }
            }

            CONST VEA_ICO_FILE_ENTRY *Selected = &Entries[BestIndex];
            if (Selected->ImageOffset <= FileSize &&
                Selected->BytesInResource <= FileSize - Selected->ImageOffset)
            {
                hIcon = UserpCreateIconFromDib(
                    NULL,
                    FileData + Selected->ImageOffset,
                    Selected->BytesInResource
                );
            }
        }
    }

    RtlFreeHeap(RtlGetProcessHeap(), 0, FileData);
    return hIcon;
}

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
    if (!name || name[0] == '\0')
    {
        DPRINT("[USERAPI/IMG] LoadImageA invalid param: type=%u fuLoad=0x%X name=%p\n",
               type, fuLoad, name);
        return NULL;
    }

    if (type == IMAGE_ICON)
    {
        if (fuLoad & LR_LOADFROMFILE)
        {
            return (HANDLE)UserpLoadIconFromFile(name, cx, cy);
        }

        return (HANDLE)UserpCreateIconFromGroupResource(
            hInst,
            UserFindResourceEx(
                hInst,
                MAKEINTRESOURCE(RT_GROUP_ICON),
                name,
                LANG_NEUTRAL
            ),
            cx,
            cy
        );
    }

    if (type != IMAGE_BITMAP || !(fuLoad & LR_LOADFROMFILE))
    {
        DPRINT("[USERAPI/IMG] LoadImageA unsupported type=%u fuLoad=0x%X\n", type, fuLoad);
        return NULL;
    }

    PUCHAR FileBuf;
    ULONG FileSize;
    if (!UserpReadImageFile(name, &FileBuf, &FileSize))
    {
        return NULL;
    }

    if (FileSize == INVALID_FILE_SIZE ||
        FileSize < sizeof(VEA_BMP_FILE_HEADER) + sizeof(VEA_BMP_INFO_HEADER) ||
        FileSize > 16 * 1024 * 1024)
    {
        DPRINT("[USERAPI/IMG] LoadImageA invalid FileSize=%lu\n", FileSize);
        RtlFreeHeap(RtlGetProcessHeap(), 0, FileBuf);
        return NULL;
    }

    PVOID Heap = RtlGetProcessHeap();

    PVEA_BMP_FILE_HEADER Bmf = (PVEA_BMP_FILE_HEADER)FileBuf;
    PVEA_BMP_INFO_HEADER Bmi = (PVEA_BMP_INFO_HEADER)(FileBuf + sizeof(VEA_BMP_FILE_HEADER));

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

    return (HANDLE)hBmp;
}

HICON
WINAPI
LoadIconA(
    IN HINSTANCE hInstance,
    IN PSTR      lpIconName
)
{
    if (!lpIconName)
    {
        return NULL;
    }

    CONST RESOURCE_DATA_ENTRY *GroupResource = UserFindResourceEx(
        hInstance,
        MAKEINTRESOURCE(RT_GROUP_ICON),
        lpIconName,
        LANG_NEUTRAL
    );
    HICON hIc = UserpCreateIconFromGroupResource(hInstance, GroupResource, 32, 32);
    KdPrintf("[USERAPI] LoadIconA(%p) -> Group=%p, hIcon=%p\n", lpIconName, GroupResource, hIc);
    return hIc;
}

HICON
WINAPI
ExtractIconA(
    IN HINSTANCE hInst,
    IN PCSTR     lpExeFileName,
    IN UINT      nIconIndex
)
{
    UNREFERENCED_PARAMETER(hInst);

    if (!lpExeFileName || lpExeFileName[0] == '\0')
    {
        return NULL;
    }

    HMODULE hModule = LoadLibraryA(lpExeFileName);
    if (!hModule)
    {
        return NULL;
    }

    if (nIconIndex == (UINT)-1)
    {
        ULONG IconCount = 0;
        while (UserFindResourceByIndex(
                   hModule,
                   MAKEINTRESOURCE(RT_GROUP_ICON),
                   IconCount,
                   LANG_NEUTRAL))
        {
            IconCount++;
        }
        return (HICON)(ULONG_PTR)IconCount;
    }

    CONST RESOURCE_DATA_ENTRY *GroupResource = UserFindResourceByIndex(
        hModule,
        MAKEINTRESOURCE(RT_GROUP_ICON),
        nIconIndex,
        LANG_NEUTRAL
    );
    return UserpCreateIconFromGroupResource(hModule, GroupResource, 32, 32);
}

/* EOF */