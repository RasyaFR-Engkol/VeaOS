#pragma once

#define VEAPI_MAX_HANDLES           2048
#define VEAPI_INVALID_HANDLE_INDEX  0

/* Bitfield encoding for 32-bit HANDLE */
#define VEA_HANDLE_INDEX_MASK       0x0000FFFFUL
#define VEA_HANDLE_TYPE_SHIFT       16
#define VEA_HANDLE_TYPE_MASK        0x007F0000UL
#define VEA_HANDLE_STOCK_FLAG       0x00800000UL
#define VEA_HANDLE_UNIQUE_SHIFT     24
#define VEA_HANDLE_UNIQUE_MASK      0xFF000000UL

/* Entry flags internal */
#define VEA_HENTRY_IN_USE           0x01
#define VEA_HENTRY_STOCK            0x02
#define VEA_HENTRY_PUBLIC           0x04 
#define VEA_HENTRY_DESTROYING       0x08

typedef enum _VEA_HANDLE_TYPE {
    VEA_TYPE_FREE       = 0,
    VEA_TYPE_WINDOW     = 1,    /* HWND */
    VEA_TYPE_DC         = 2,    /* HDC */
    VEA_TYPE_BRUSH      = 3,    /* HBRUSH */
    VEA_TYPE_PEN        = 4,    /* HPEN */
    VEA_TYPE_FONT       = 5,    /* HFONT */
    VEA_TYPE_BITMAP     = 6,    /* HBITMAP */
    VEA_TYPE_REGION     = 7,    /* HRGN */
    VEA_TYPE_MENU       = 8,    /* HMENU */
    VEA_TYPE_CURSOR     = 9,    /* HCURSOR / HICON */
    VEA_TYPE_FONTRES    = 10,   /* HFONT */
    VEA_TYPE_ICON       = 11,   /* HICON */
    VEA_TYPE_MAX
} VEA_HANDLE_TYPE;

typedef struct _VEAPI_HANDLE_ENTRY {
    PVOID       Object;        
    PEPROCESS   OwnerProcess;  
    UCHAR       Type;           
    UCHAR       Flags;        
    UCHAR       Unique;        
    UCHAR       Reserved;
    USHORT      NextFree;      
    USHORT      LockCount;      
} VEAPI_HANDLE_ENTRY, *PVEAPI_HANDLE_ENTRY;

/* Helper Macros */
#define VEA_MAKE_HANDLE(Idx, Type, Stock, Uniq) \
    ((HANDLE)(ULONG_PTR)( \
        ((ULONG)(Idx) & VEA_HANDLE_INDEX_MASK) | \
        (((ULONG)(Type) << VEA_HANDLE_TYPE_SHIFT) & VEA_HANDLE_TYPE_MASK) | \
        ((Stock) ? VEA_HANDLE_STOCK_FLAG : 0UL) | \
        (((ULONG)(Uniq) << VEA_HANDLE_UNIQUE_SHIFT) & VEA_HANDLE_UNIQUE_MASK) \
    ))

#define VEA_HANDLE_INDEX(h) \
    ((USHORT)((ULONG_PTR)(h) & VEA_HANDLE_INDEX_MASK))

#define VEA_HANDLE_TYPE_OF(h) \
    ((VEA_HANDLE_TYPE)(((ULONG_PTR)(h) & VEA_HANDLE_TYPE_MASK) >> VEA_HANDLE_TYPE_SHIFT))

#define VEA_HANDLE_IS_STOCK(h) \
    ((((ULONG_PTR)(h)) & VEA_HANDLE_STOCK_FLAG) != 0)

#define VEA_HANDLE_UNIQUE(h) \
    ((UCHAR)(((ULONG_PTR)(h) & VEA_HANDLE_UNIQUE_MASK) >> VEA_HANDLE_UNIQUE_SHIFT))

VEASTATUS
VEAPI
VpHandleTableInitialize(VOID);

HANDLE
VEAPI
VpCreateHandle(
    IN PVOID           Object,
    IN VEA_HANDLE_TYPE Type,
    IN UCHAR           EntryFlags
);

PVOID
VEAPI
VpLookupHandle(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE ExpectedType,
    IN BOOLEAN         EnforceOwner
);

BOOLEAN
VEAPI
VpDestroyHandle(
    IN HANDLE          hObj,
    IN VEA_HANDLE_TYPE ExpectedType,
    IN BOOLEAN         EnforceOwner
);

VOID
VEAPI
VpCleanupProcessHandles(
    IN PEPROCESS Process
);

VOID
VEAPI
VpDestroyProcessHandles(
    IN PEPROCESS Process
);