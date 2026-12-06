#pragma once

#include <psdk/userapi.h>
#include <psdk/gdiapi.h>


#define GDI_USER_BITMAP_MAGIC  0x504D4256 /* 'VBMP' */

typedef struct _GDI_USER_BITMAP {
    LIST_ENTRY ListEntry;
    ULONG      Magic;
    INT        Width;
    INT        Height;
    PULONG     Pixels;
} GDI_USER_BITMAP, *PGDI_USER_BITMAP;


typedef struct _GDI_DC_ATTR {
    LIST_ENTRY ListEntry;
    HDC        hDC;
    BOOLEAN    IsMemoryDc;     /* TRUE hanya jika dibuat lewat CreateCompatibleDC */
    ULONG      TextColor;
    ULONG      BkColor;
    INT        BkMode;
    HBITMAP    SelectedBitmap;
} GDI_DC_ATTR, *PGDI_DC_ATTR;

PGDI_DC_ATTR
GdipFindDcAttr(
    IN HDC hDC
);

// FIXME: Call syscall VEAPI
HDC
WINAPI
CreateCompatibleDC(
    IN HDC hdc
);

PGDI_USER_BITMAP
VEAPI
GdipGetUserBitmap(
    IN HBITMAP hBmp
);

BOOLEAN
VEAPI
GdipDeleteUserBitmap(
    IN HBITMAP hBmp
);

/* EOF */