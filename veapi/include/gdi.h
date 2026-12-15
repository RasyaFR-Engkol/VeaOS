#pragma once

#define TRANSPARENT 1
#define OPAQUE      2

typedef struct _VEAGDI_SURFACE {
    ULONG   Width;              /* Lebar dalam pixel (misal: 800) */
    ULONG   Height;             /* Tinggi dalam pixel (misal: 600) */
    ULONG   Pitch;              /* Bytes per scanline (misal: 3200) */
    ULONG   BitsPerPixel;       /* 32 bpp */
    ULONG   BytesPerPixel;      /* 4 byte (BitsPerPixel / 8) */
    PVOID   Scan0;              /* Pointer ke baris pixel pertama (LFB / RAM buffer) */
    SIZE_T  BufferSize;         /* Total ukuran buffer dalam byte */
    BOOLEAN IsPrimary;          /* TRUE kalau nunjuk langsung ke VRAM/LFB */

    /* Mask warna dari VIDEO_MODE_INFORMATION */
    ULONG   RedMask;
    ULONG   GreenMask;
    ULONG   BlueMask;
} VEAGDI_SURFACE, *PVEAGDI_SURFACE;

typedef struct _VEAPI_DISPLAY_DEVICE {
    BOOLEAN                  IsInitialized;
    BOOLEAN                  ScreenEnabled;

    /* Koneksi Object Manager ke /Device/Display0 */
    PFILE_OBJECT             DisplayFileObject;
    PDEVICE_OBJECT           DisplayDeviceObject;

    /* Data mentah hasil query dari vbedisplay via graphicclass */
    VIDEO_MODE_INFORMATION   ModeInfo;
    VIDEO_MEMORY_INFORMATION MemoryInfo;

    /* Surface aktif untuk rendering GDI */
    VEAGDI_SURFACE           PrimarySurface;
    PVEAGDI_SURFACE          BackBuffer;        /* Opsional: buat double-buffering nanti */

    /* State desktop & kursor dasar */
    LONG                     CursorX;
    LONG                     CursorY;
    BOOLEAN                  CursorVisible;
} VEAPI_DISPLAY_DEVICE, *PVEAPI_DISPLAY_DEVICE;

#define PDEV_DISPLAY        0x00000001
#define PDEV_ENABLED        0x00000002
#define PDEV_HARDWARE_ACCEL 0x00000004

typedef struct _VEAGDI_DRIVER_FUNCTIONS {
    PVOID   DriverContext;
    DHPDEV  (VEAPI *DrvEnablePDEV)(PDEVICE_OBJECT DeviceObject,
                                   PVIDEO_MODE_INFORMATION ModeInfo,
                                   HDEV hdev);
    VOID    (VEAPI *DrvCompletePDEV)(DHPDEV dhpdev, HDEV hdev);
    VOID    (VEAPI *DrvDisablePDEV)(DHPDEV dhpdev);
    BOOLEAN (VEAPI *DrvEnableSurface)(DHPDEV dhpdev, PVEAGDI_SURFACE OutSurface);
    VOID    (VEAPI *DrvDisableSurface)(DHPDEV dhpdev);
    BOOLEAN (VEAPI *DrvBitBlt)(PVEAGDI_SURFACE Dst, PVEAGDI_SURFACE Src,
                               LONG DstX, LONG DstY, ULONG W, ULONG H, LONG SrcX, LONG SrcY);
    BOOLEAN (VEAPI *DrvFillRect)(PVEAGDI_SURFACE Dst, LONG X, LONG Y,
                                 ULONG W, ULONG H, ULONG ColorARGB);
    VOID    (VEAPI *DrvPresentRect)(DHPDEV dhpdev, LONG X, LONG Y, ULONG W, ULONG H);
    VOID    (VEAPI *DrvMovePointer)(DHPDEV dhpdev, LONG X, LONG Y);
} VEAGDI_DRIVER_FUNCTIONS, *PVEAGDI_DRIVER_FUNCTIONS;

typedef struct _GDI_PDEV {
    LIST_ENTRY              ListEntry;
    DHPDEV                  dhpdev;     
    VEAGDI_DRIVER_FUNCTIONS pfn;        
    VEAGDI_SURFACE          PrimarySurface;   
    PVEAGDI_SURFACE         BackBuffer;    
    LONG                    CursorX;
    LONG                    CursorY;
    ULONG                   Flags;       
    PFILE_OBJECT            DisplayFileObject;
} GDI_PDEV, *PGDI_PDEV;

typedef struct _GDI_LDEV {
    LIST_ENTRY              ListEntry;
    ULONG                   RefCount;
    VEAGDI_DRIVER_FUNCTIONS pfn;
} GDI_LDEV, *PGDI_LDEV;

extern PGDI_PDEV gPrimaryPdev;

#define GDI_DC_MAGIC  0x43444947  /* 'GIDC' */

typedef struct _GDI_DC_OBJECT {
    ULONG       Magic;
    LIST_ENTRY  ListEntry;
    BOOLEAN Used;
    PGDI_PDEV   pPdev;
    HDC     hDC;
    HWND    hWnd;
    LONG    OriginX;
    LONG    OriginY;
    LONG    ClipLeft;
    LONG    ClipTop;
    LONG    ClipRight;
    LONG    ClipBottom;
    ULONG   TextColor;
    ULONG   BkColor;
    INT     BkMode;         /* TRANSPARENT atau OPAQUE */
    LONG    PenX;           /* Posisi pena aktif untuk MoveToEx / LineTo */
    LONG    PenY;
    HFONT   hFont;
    HBRUSH  hBrush;
    HPEN    hPen;
    BOOLEAN HasDirty;
    LONG    DirtyLeft;
    LONG    DirtyTop;
    LONG    DirtyRight;
    LONG    DirtyBottom;
    BOOLEAN IsMemoryDc;
    HBITMAP hBitmap;
} GDI_DC_OBJECT, *PGDI_DC_OBJECT;

#define WND_BORDER_WIDTH    3
#define WND_TITLEBAR_HEIGHT 28
#define WND_CORNER_RADIUS   6
#define WND_SHADOW_HEIGHT   6
#define WND_SHADOW_OFFSET_X 2
#define WND_MENUBAR_HEIGHT 20

HDC  VEAPI GdiCreateWindowDC(IN HWND hWnd, IN LONG OriginX, IN LONG OriginY, IN ULONG Width, IN ULONG Height);
BOOLEAN VEAPI GdiReleaseWindowDC(IN HDC hdc);

BOOLEAN VEAPI VeaGdiFillRect(IN HDC hdc, IN CONST PRECT lprc, IN ULONG ColorARGB);
BOOLEAN VEAPI VeaGdiFillRectInternal(IN HDC hdc, IN CONST RECT *Rect, IN ULONG ColorARGB);
ULONG   VEAPI VeaGdiSetPixel(IN HDC hdc, IN INT X, IN INT Y, IN ULONG ColorARGB);
ULONG   VEAPI VeaGdiGetPixel(IN HDC hdc, IN INT X, IN INT Y);
BOOLEAN VEAPI VeaGdiLineTo(IN HDC hdc, IN INT X1, IN INT Y1, IN INT X2, IN INT Y2, IN ULONG ColorARGB);
BOOLEAN VEAPI VeaGdiInvertRect(IN HDC hdc, IN CONST PRECT lprc);
BOOLEAN VEAPI VeaGdiDrawFocusRect(IN HDC hdc, IN CONST PRECT lprc);
BOOLEAN VEAPI VeaGdiGradientFill(IN HDC hdc, IN CONST PRECT lprc, IN ULONG ColorStartARGB, IN ULONG ColorEndARGB, IN BOOLEAN Vertical);
BOOLEAN VEAPI VeaGdiTransparentBlt(IN HDC hdc, IN INT DstX, IN INT DstY, IN ULONG Width, IN ULONG Height, IN CONST PULONG Pixels, IN ULONG SourceWidth, IN ULONG SourceHeight, IN INT SrcX, IN INT SrcY, IN ULONG TransparentColorRGB);
BOOLEAN VEAPI VeaGdiAlphaBlend(IN HDC hdc, IN INT DstX, IN INT DstY, IN ULONG Width, IN ULONG Height, IN CONST PULONG Pixels, IN ULONG SourceWidth, IN ULONG SourceHeight, IN INT SrcX, IN INT SrcY, IN UCHAR Alpha);
BOOLEAN VEAPI VeaGdiDrawGlyph(IN HDC hdc, IN INT X, IN INT Y, IN CONST UCHAR GlyphBitmap[16], IN ULONG TextColorARGB, IN ULONG BkColorARGB, IN BOOLEAN TransparentBk);

VOID
VEAPI
EngFillRect32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN ULONG Width,
    IN ULONG Height,
    IN ULONG ColorARGB
);

VOID
VEAPI
EngSetPixel32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN ULONG ColorARGB
);

ULONG
VEAPI
EngGetPixel32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y
);

VOID
VEAPI
EngLineTo32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X1,
    IN LONG Y1,
    IN LONG X2,
    IN LONG Y2,
    IN ULONG ColorARGB
);

VOID
VEAPI
EngInvertRect32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN ULONG Width,
    IN ULONG Height
);

VOID
VEAPI
EngGradientFill32(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN ULONG Width,
    IN ULONG Height,
    IN ULONG ColorStartARGB,
    IN ULONG ColorEndARGB,
    IN BOOLEAN Vertical
);

VOID
VEAPI
EngBitBlt32(
    IN PVEAGDI_SURFACE DstSurface,
    IN LONG DstX,
    IN LONG DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN PVEAGDI_SURFACE SrcSurface,
    IN LONG SrcX,
    IN LONG SrcY
);

VOID
VEAPI
EngTransparentBlt32(
    IN PVEAGDI_SURFACE DstSurface,
    IN LONG DstX,
    IN LONG DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN PVEAGDI_SURFACE SrcSurface,
    IN LONG SrcX,
    IN LONG SrcY,
    IN ULONG TransparentColorRGB
);

VOID
VEAPI
EngAlphaBlend32(
    IN PVEAGDI_SURFACE DstSurface,
    IN LONG DstX,
    IN LONG DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN PVEAGDI_SURFACE SrcSurface,
    IN LONG SrcX,
    IN LONG SrcY,
    IN UCHAR ConstantAlpha
);

VOID
VEAPI
EngDrawGlyph8x16(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN CONST UCHAR GlyphBitmap[16],
    IN ULONG TextColorARGB,
    IN ULONG BkColorARGB,
    IN BOOLEAN TransparentBk
);

BOOLEAN
VEAPI
VeaGdiDrawImage(
    IN HDC          hdc,
    IN INT          DstX,
    IN INT          DstY,
    IN ULONG        Width,
    IN ULONG        Height,
    IN CONST PULONG Pixels,
    IN UCHAR        Alpha
);

VOID
VEAPI
EngDrawGlyphAlpha8(
    IN PVEAGDI_SURFACE Surface,
    IN LONG X,
    IN LONG Y,
    IN ULONG Width,
    IN ULONG Height,
    IN LONG Pitch,
    IN CONST UCHAR *AlphaBitmap,
    IN ULONG TextColorARGB
);

VEASTATUS
VEAPI
GdiInitializeFontEngine(VOID);

PGDI_DC_OBJECT
VEAPI
VeaGdiGetDc(
    IN HDC hdc
);

BOOLEAN
VeaGdiCreateSurfaceView(
    IN PGDI_DC_OBJECT Dc,
    OUT PVEAGDI_SURFACE View,
    OUT PLONG ViewOriginX,
    OUT PLONG ViewOriginY
);

BOOLEAN
VEAPI
VeaGdiDrawText(
    IN HDC hdc,
    IN INT X,
    IN INT Y,
    IN CONST CHAR *Text,
    IN ULONG ColorARGB
);

BOOLEAN
VEAPI
VeaGdiGetTextExtent(
    IN CONST CHAR *Text,
    OUT PULONG OutWidth,
    OUT PULONG OutHeight
);

#define GDI_FACE_MAGIC  0x45434146
#define GDI_FONT_MAGIC  0x544E4647

#define FONT_POOL_ALLOC(Size)   UlAllocatePoolWithTag(NonPagedPool, (Size), 'ft22')
#define FONT_POOL_FREE(Ptr)     UlFreePool((Ptr))

#define FONT_CACHE_FIRST_CHAR   32
#define FONT_CACHE_LAST_CHAR    126
#define FONT_CACHE_COUNT        (FONT_CACHE_LAST_CHAR - FONT_CACHE_FIRST_CHAR + 1)
#define FONT_DEFAULT_PIXEL_SIZE 14

typedef struct FT_FaceRec_*  FT_Face;

typedef struct _GDI_CACHED_GLYPH {
    BOOLEAN Valid;
    ULONG   Width;
    ULONG   Rows;
    LONG    Pitch;
    INT     BitmapLeft;
    INT     BitmapTop;
    INT     AdvanceX;
    PUCHAR  AlphaBuffer;
} GDI_CACHED_GLYPH, *PGDI_CACHED_GLYPH;

typedef struct _GDI_LOADED_FACE {
    ULONG       Magic;
    LIST_ENTRY  ListEntry;
    ULONG       RefCount;
    ULONG       Flags;           
    BOOLEAN     Registered;        
    BOOLEAN     IsMemoryFont;     
    PEPROCESS   OwnerProcess;     
    CHAR        FilePath[256];
    CHAR        FamilyName[64];   
    ULONG       Weight;          
    BOOLEAN     Italic;
    PVOID       FileBuffer;
    ULONG       FileSize;
    FT_Face     Face;
} GDI_LOADED_FACE, *PGDI_LOADED_FACE;

typedef struct _GDI_FONT_OBJECT {
    LIST_ENTRY        ListEntry;
    ULONG             Magic;
    ULONG             RefCount;       /* Jumlah HFONT aktif yang mereferensikan cache ini */
    PGDI_LOADED_FACE  ParentFace;
    ULONG             PixelHeight;
    INT               Ascender;
    INT               LineHeight;
    GDI_CACHED_GLYPH  Glyphs[FONT_CACHE_COUNT];
} GDI_FONT_OBJECT, *PGDI_FONT_OBJECT;

#define DEFAULT_SYSTEM_FONT_PATH "D1P1:/VeaOS/Fonts/VerdanaNow.ttf"

HFONT
VEAPI
VeaGdiCreateFont(
    IN INT         nHeight,
    IN INT         fnWeight,
    IN BOOLEAN     bItalic,
    IN CONST CHAR *lpszFace
);

HFONT
VEAPI
VeaGdiSelectFont(
    IN HDC hdc,
    IN HFONT hFont
);

BOOLEAN
VEAPI
VeaGdiDeleteFont(
    IN HFONT hFont
);

BOOLEAN
VEAPI
VeaGdiGetTextExtentFont(
    IN HDC hdc,
    IN CONST CHAR *Text,
    OUT PULONG OutWidth,
    OUT PULONG OutHeight
);

#define GDI_POOL_ALLOC(_Sizeof) UlAllocatePoolWithTag(PagedPool, _Sizeof, 'GIDC')
#define GDI_POOL_FREE(_Pointer) UlFreePoolWithTag(_Pointer, 'GIDC')

VOID
GdipInitializeDcManager(VOID);

#define MAX_CURSOR_SIZE 64

typedef struct _GDI_CURSOR_STATE {
    BOOLEAN HasShape;
    BOOLEAN DrawnOnScreen;
    INT     ShowCount;      /* Standar Win32: tampil jika ShowCount >= 0 */
    LONG    DrawnX;
    LONG    DrawnY;
    LONG    HotX;
    LONG    HotY;
    ULONG   Width;
    ULONG   Height;
    ULONG   Pixels[MAX_CURSOR_SIZE * MAX_CURSOR_SIZE];
    ULONG   SaveUnder[MAX_CURSOR_SIZE * MAX_CURSOR_SIZE];
} GDI_CURSOR_STATE;

VOID
VEAPI
EngMovePointer(
    IN LONG NewX,
    IN LONG NewY
);

VOID
VEAPI
EngShowPointer(VOID);

VOID
VEAPI
EngHidePointer(VOID);

HDC
VEAPI
VeaUserGetDCEx(
    IN HWND   hWnd,
    IN HANDLE hrgnClip,
    IN ULONG  Flags
);

BOOLEAN
VEAPI
VeaGdiDeleteDC(
    IN HDC hdc
);

typedef enum _VEA_GDI_BLIT_KIND
{
    VeaGdiBlitCopy,
    VeaGdiBlitTransparent,
    VeaGdiBlitAlpha
} VEA_GDI_BLIT_KIND;

static FORCEINLINE PVEAGDI_SURFACE
EngGetPdevTargetSurface(
    IN PGDI_PDEV pPdev
)
{
    if (!pPdev || !(pPdev->Flags & PDEV_ENABLED))
    {
        return NULL;
    }

    return (pPdev->BackBuffer != NULL)
           ? pPdev->BackBuffer
           : &pPdev->PrimarySurface;
}

static FORCEINLINE PVEAGDI_SURFACE
EngGetTargetSurface(VOID)
{
    return EngGetPdevTargetSurface(gPrimaryPdev);
}

BOOLEAN
VEAPI
EngQueryPrimaryDisplaySize(
    OUT PULONG OutWidth  OPTIONAL,
    OUT PULONG OutHeight OPTIONAL
);

VOID
VEAPI
EngPresentRect(
    IN LONG X,
    IN LONG Y,
    IN ULONG Width,
    IN ULONG Height
);

ULONG
VeaGdiCreateSurfaceViews(
    IN  PGDI_DC_OBJECT  Dc,
    OUT PVEAGDI_SURFACE Views,
    OUT PLONG           ViewOriginsX,
    OUT PLONG           ViewOriginsY,
    IN  ULONG           MaxViews
);

FORCEINLINE ULONG
WndBlendShadowPixel(
    IN ULONG BasePixel,
    IN UCHAR Alpha
)
{
    ULONG Inv = 255 - (ULONG)Alpha;
    ULONG R = (((BasePixel >> 16) & 0xFF) * Inv + 127) / 255;
    ULONG G = (((BasePixel >> 8)  & 0xFF) * Inv + 127) / 255;
    ULONG B = ((BasePixel         & 0xFF) * Inv + 127) / 255;
    return 0xFF000000 | (R << 16) | (G << 8) | B;
}

#define MAX_ENUM_WINDOWS    4096

#define WND_CAPBTN_SIZE     21
#define WND_CAPBTN_GAP      3
#define WND_CAPBTN_MARGIN_R 6
#define WND_CAPBTN_TOP      4

#define GDI_BRUSH_MAGIC         0x48524247  /* 'GBRH' */
#define GDI_PEN_MAGIC           0x4E455047  /* 'GPEN' */

typedef struct _GDI_BRUSH_OBJECT
{
    ULONG   Magic;
    ULONG   Style;          /* BS_SOLID, BS_NULL */
    ULONG   ColorARGB;
    BOOLEAN StockObject;
} GDI_BRUSH_OBJECT, *PGDI_BRUSH_OBJECT;

typedef struct _GDI_PEN_OBJECT
{
    ULONG   Magic;
    ULONG   Style;          /* PS_SOLID, PS_NULL */
    ULONG   Width;
    ULONG   ColorARGB;
    BOOLEAN StockObject;
} GDI_PEN_OBJECT, *PGDI_PEN_OBJECT;

FORCEINLINE ULONG
GdipNormalizeArgb(
    IN ULONG Color
)
{
    /* Convert COLORREF 0x00BBGGRR to opaque ARGB for GDI surfaces. */
    if ((Color & 0xFF000000) == 0)
    {
        ULONG Red   = Color & 0xFF;
        ULONG Green = (Color >> 8) & 0xFF;
        ULONG Blue  = (Color >> 16) & 0xFF;
        return 0xFF000000 | (Red << 16) | (Green << 8) | Blue;
    }
    return Color;
}

HPEN
VEAPI
VeaGdiCreatePen(
    IN INT   fnPenStyle,
    IN INT   nWidth,
    IN ULONG crColor
);

HBRUSH
VEAPI
VeaGdiCreateSolidBrush(
    IN ULONG crColor
);

HGDIOBJ
VEAPI
VeaGdiGetStockObject(
    IN INT fnObject
);

VOID
VEAPI
GdipInitializeGdiObjects(VOID);

BOOLEAN
VEAPI
GdipResolvePenInfo(
    IN  HPEN   hpen,
    OUT PULONG OutColorARGB,
    OUT PULONG OutWidth
);

BOOLEAN
VEAPI
GdipResolveBrushColor(
    IN  HBRUSH hbr,
    OUT PULONG OutColorARGB
);


HBRUSH
VEAPI
VeaGdiCreateSolidBrush(
    IN ULONG crColor
);

HPEN
VEAPI
VeaGdiCreatePen(
    IN INT   fnPenStyle,
    IN INT   nWidth,
    IN ULONG crColor
);

HGDIOBJ
VEAPI
VeaGdiGetStockObject(
    IN INT fnObject
);

HGDIOBJ
VEAPI
VeaGdiSelectObject(
    IN HDC     hdc,
    IN HGDIOBJ hgdiobj
);

BOOLEAN
VEAPI
VeaGdiDeleteObject(
    IN HGDIOBJ hObject
);

BOOLEAN
VEAPI
VeaGdiMoveToEx(
    IN  HDC     hdc,
    IN  INT     X,
    IN  INT     Y,
    OUT LPPOINT lpPoint OPTIONAL
);

BOOLEAN
VEAPI
VeaGdiLineToCurrent(
    IN HDC hdc,
    IN INT nXEnd,
    IN INT nYEnd
);

BOOLEAN
VEAPI
VeaGdiRectangle(
    IN HDC hdc,
    IN INT nLeftRect,
    IN INT nTopRect,
    IN INT nRightRect,
    IN INT nBottomRect
);

BOOLEAN
VEAPI
VeaGdiFillRectBrush(
    IN HDC         hdc,
    IN CONST PRECT lprc,
    IN HBRUSH      hbr
);

BOOLEAN
VEAPI
VeaGdiFrameRect(
    IN HDC         hdc,
    IN CONST PRECT lprc,
    IN HBRUSH      hbr
);

INT
VEAPI
VeaGdiAddFontResourceEx(
    IN CONST CHAR *FilePath,
    IN ULONG       Flags,
    IN PVOID       Reserved OPTIONAL
);

BOOLEAN
VEAPI
VeaGdiRemoveFontResourceEx(
    IN CONST CHAR *FilePath,
    IN ULONG       Flags,
    IN PVOID       Reserved OPTIONAL
);

HANDLE
VEAPI
VeaGdiAddFontMemResourceEx(
    IN  PVOID  FontData,
    IN  ULONG  FontSize,
    IN  PVOID  Reserved OPTIONAL,
    OUT PULONG OutNumFonts OPTIONAL
);

BOOLEAN
VEAPI
VeaGdiRemoveFontMemResourceEx(
    IN HANDLE hFontResource
);

#define FONT_MAX_FILE_SIZE (16 * 1024 * 1024)

VOID
VEAPI
GdiAccumulateDirtyRect(
    IN PGDI_DC_OBJECT Dc,
    IN LONG           Left,
    IN LONG           Top,
    IN LONG           Right,
    IN LONG           Bottom
);

VOID
WndBlitMoveWindow(
    IN PVEAGDI_SURFACE Surface,
    IN LONG            OldX,
    IN LONG            OldY,
    IN LONG            NewX,
    IN LONG            NewY,
    IN LONG            Width,
    IN LONG            Height
);

#define MAX_VISIBLE_CLIP_RECTS 64

typedef struct _GDI_SURFACE_VIEW_BATCH {
    VEAGDI_SURFACE Views[MAX_VISIBLE_CLIP_RECTS];
    LONG           OriginsX[MAX_VISIBLE_CLIP_RECTS];
    LONG           OriginsY[MAX_VISIBLE_CLIP_RECTS];
} GDI_SURFACE_VIEW_BATCH, *PGDI_SURFACE_VIEW_BATCH;

VOID
VEAPI
GdipInitializeLookasideLists(VOID);

PRECT
VEAPI
GdipAllocClipRects(VOID);

VOID
VEAPI
GdipFreeClipRects(
    IN PRECT Rects
);

ULONG
VEAPI
GdipAcquireSurfaceViews(
    IN  PGDI_DC_OBJECT           Dc,
    OUT PGDI_SURFACE_VIEW_BATCH *OutBatch
);

VOID
VEAPI
GdipReleaseSurfaceViews(
    IN PGDI_SURFACE_VIEW_BATCH Batch
);

BOOLEAN
VEAPI
VeaGdiStretchBlt(
    IN HDC   hdc,
    IN INT   DstX,
    IN INT   DstY,
    IN ULONG DstWidth,
    IN ULONG DstHeight,
    IN HDC   hdcSrc,
    IN INT   SrcX,
    IN INT   SrcY,
    IN ULONG SrcWidth,
    IN ULONG SrcHeight
);

VOID
VEAPI
CurCompositeToPdevRect(
    IN PGDI_PDEV pPdev,
    IN LONG      ClipX,
    IN LONG      ClipY,
    IN ULONG     ClipW,
    IN ULONG     ClipH
);

VOID
VEAPI
EngPresentPdevRect(
    IN PGDI_PDEV pPdev,
    IN LONG      X,
    IN LONG      Y,
    IN ULONG     Width,
    IN ULONG     Height
);

#define GDI_BITMAP_MAGIC    0x504D5442UL /* 'BTMP' */
#define GDI_MAX_BITMAP_DIM  8192UL

typedef struct _GDI_BITMAP_OBJECT {
    ULONG   Magic;
    ULONG   Width;
    ULONG   Height;
    ULONG   Pitch;
    ULONG   BitsPerPixel;
    ULONG   PixelBytes;
    LONG    SelectedByDc;   /* Jumlah Memory DC yang sedang memilih bitmap ini */
    BOOLEAN StockObject;
    PULONG  Pixels;         /* Buffer piksel 32-bpp ARGB di kernel pool */
} GDI_BITMAP_OBJECT, *PGDI_BITMAP_OBJECT;

VOID
VEAPI
GdipInitializeDefaultBitmap(VOID);

PGDI_BITMAP_OBJECT
VEAPI
GdipValidateBitmapHandle(
    IN HBITMAP hBitmap
);

PGDI_BITMAP_OBJECT
VEAPI
GdipResolveDcBitmap(
    IN PGDI_DC_OBJECT Dc
);

HBITMAP
VEAPI
VeaGdiCreateBitmap(
    IN INT         nWidth,
    IN INT         nHeight,
    IN UINT        nPlanes,
    IN UINT        nBitCount,
    IN CONST VOID *lpBits OPTIONAL
);

HBITMAP
VEAPI
VeaGdiCreateCompatibleBitmap(
    IN HDC hdc,
    IN INT nWidth,
    IN INT nHeight
);

HDC
VEAPI
VeaGdiCreateCompatibleDC(
    IN HDC hdc
);

BOOLEAN
VEAPI
VeaGdiGetBitmapInfo(
    IN  HBITMAP hBitmap,
    OUT PBITMAP OutBitmap
);

BOOLEAN
VEAPI
VeaGdiDeleteBitmap(
    IN HBITMAP hBitmap
);

PGDI_DC_OBJECT
VEAPI
GdipAllocateDc(VOID);

HBITMAP
VEAPI
GdipGetDefaultStockBitmap(VOID);

PGDI_FONT_OBJECT
GdipValidateFontHandle(
    IN HFONT hFont
);

VOID
GdipInitBitmapSourceSurface(
    IN  PGDI_BITMAP_OBJECT Bmp,
    OUT PVEAGDI_SURFACE    OutSurface
);

BOOLEAN
VEAPI
VeaGdiBitBlt(
    IN HDC   hdc,
    IN INT   DstX,
    IN INT   DstY,
    IN ULONG Width,
    IN ULONG Height,
    IN HDC   hdcSrc,
    IN INT   SrcX,
    IN INT   SrcY
);

#define CUR_OBJECT_MAGIC        0x43555253  /* 'CURS' */

#define CUR_FLAG_SYSTEM         0x00000001
#define CUR_FLAG_ICON           0x00000002

typedef struct _CUR_OBJECT {
    ULONG     Magic;
    BOOLEAN   SystemCursor;
    BOOLEAN   IsIcon;
    ULONG     Width;
    ULONG     Height;
    LONG      HotX;
    LONG      HotY;
    PEPROCESS OwnerProcess;
    ULONG     Pixels[1];    /* Variable-length Width * Height ARGB */
} CUR_OBJECT, *PCUR_OBJECT;

HCURSOR
VEAPI
VeaUserCreateCursor(
    IN ULONG        Width,
    IN ULONG        Height,
    IN LONG         HotX,
    IN LONG         HotY,
    IN ULONG        Flags,
    IN CONST ULONG *PixelsARGB
);

HCURSOR
VEAPI
VeaUserSetCursor(
    IN HCURSOR hCursor
);

HCURSOR
VEAPI
VeaUserGetCursor(VOID);

BOOLEAN
VEAPI
VeaUserDestroyCursor(
    IN HCURSOR hCursor
);

BOOLEAN
VEAPI
VeaUserDrawIcon(
    IN HDC   hdc,
    IN INT   X,
    IN INT   Y,
    IN HICON hIcon
);

BOOLEAN
VEAPI
VeaUserDrawIconEx(
    IN HDC     hdc,
    IN INT     X,
    IN INT     Y,
    IN HICON   hIcon,
    IN INT     cxWidth,
    IN INT     cyWidth,
    IN UINT    istepIfAniCur,
    IN HBRUSH  hbrFlickerFreeDraw,
    IN UINT    diFlags
);

HICON
VEAPI
VeaUserCreateIcon(
    IN HINSTANCE hInstance,
    IN INT nWidth,
    IN INT nHeight,
    IN BYTE cPlanes,
    IN BYTE cBitsPixel,
    IN CONST BYTE *lpbANDbits,
    IN CONST BYTE *lpbXORbits
);

BOOLEAN
VEAPI
VeaUserDestroyIcon(
    IN HICON hIcon
);

extern HCURSOR          gCurrentCursorHandle;
extern HCURSOR          gDefaultArrowCursor;

VOID
VEAPI
UserCleanupHandleObject(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE Type,
    IN PVOID           Object
);

VOID
VEAPI
GdipCleanupHandleObject(
    IN VEA_HANDLE_TYPE Type,
    IN PVOID           Object
);

VOID
VEAPI
GdipCleanupFontObject(
    IN PGDI_FONT_OBJECT FontObj
);

VOID
VEAPI
GdipCleanupFontResource(
    IN PGDI_LOADED_FACE FaceObj
);


/* EOF */