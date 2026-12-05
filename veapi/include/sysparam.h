#pragma once

typedef struct _SYSTEM_PARAMETERS_INFO {
    KSPIN_LOCK Lock;
    BOOLEAN    Initialized;

    /* 1. Desktop & Wallpaper */
    CHAR       WallpaperPath[MAX_PATH];
    ULONG      WallpaperStyle;          /* WPSTYLE_CENTER / TILE / STRETCH */
    COLORREF   DesktopColor;            /* Warna dasar jika tanpa wallpaper */
    BOOLEAN    FontSmoothing;           /* Anti-aliasing teks */

    /* 2. Display & Work Area (krusial untuk Taskbar & Maximize window) */
    ULONG      ScreenWidth;
    ULONG      ScreenHeight;
    RECT       WorkArea;                /* Area layar dikurangi ruang taskbar */
    INT        DoubleClickWidth;        /* Toleransi geser X double-click (px) */
    INT        DoubleClickHeight;       /* Toleransi geser Y double-click (px) */

    /* 3. Window & Non-Client Metrics */
    INT        BorderWidth;             /* Lebar border window */
    INT        BorderHeight;            /* Tinggi border window */
    INT        CaptionWidth;            /* Lebar tombol caption */
    INT        CaptionHeight;           /* Tinggi titlebar (WND_TITLEBAR_HEIGHT) */
    INT        ScrollWidth;             /* Lebar scrollbar vertikal */
    INT        ScrollHeight;            /* Tinggi scrollbar horizontal */
    INT        MenuWidth;               /* Lebar item menu */
    INT        MenuHeight;              /* Tinggi menu bar */

    /* 4. Desktop Icon Grid Metrics (untuk Progman / ListView nanti) */
    INT        IconHorizontalSpacing;   /* Jarak horizontal antar ikon desktop */
    INT        IconVerticalSpacing;     /* Jarak vertikal antar ikon desktop */
    BOOLEAN    IconTitleWrap;           /* Bungkus teks nama ikon panjang */

    /* 5. Visual Effects (nyambung ke fitur veapi yang sudah ada) */
    BOOLEAN    DragFullWindows;         /* TRUE = blit isi window saat drag */
    BOOLEAN    DropShadow;              /* TRUE = aktifkan WndDrawWindowBottomShadow */
    BOOLEAN    FlatMenus;               /* TRUE = gaya menu datar ala XP */

    /* 6. Palet Warna Sistem (GetSysColor / SetSysColors) */
    COLORREF   SysColors[VEAPI_SYS_COLOR_COUNT];

    /* 7. Mouse & Input */
    INT        MouseSpeed;              /* 1..20 (default 10) */
    INT        MouseThreshold1;         /* Threshold akselerasi 1 */
    INT        MouseThreshold2;         /* Threshold akselerasi 2 */
    ULONG      DoubleClickTime;         /* Dalam milidetik (default 500 ms) */
    ULONG      WheelScrollLines;        /* Baris per notch scroll (default 3) */
    BOOLEAN    SwapMouseButtons;        /* TRUE = mode kidal (tukar L/R button) */

    /* 8. Keyboard & Caret */
    INT        KeyboardDelay;           /* 0..3 (delay sebelum auto-repeat) */
    ULONG      KeyboardSpeed;           /* 0..31 (kecepatan repeat karakter) */
    ULONG      CaretBlinkTime;          /* Dalam milidetik (default 530 ms) */
    ULONG      CaretWidth;              /* Ketebalan kursor teks (default 1 px) */

    /* 9. Audio & Screen Saver */
    BOOLEAN    BeepEnabled;             /* Bunyi peringatan sistem */
    BOOLEAN    ScreenSaveActive;        /* Status screensaver */
    ULONG      ScreenSaveTimeOut;       /* Timeout idle dalam detik */
} SYSTEM_PARAMETERS_INFO, *PSYSTEM_PARAMETERS_INFO;

extern SYSTEM_PARAMETERS_INFO gSysParams;

BOOLEAN
WINAPI
VeaUserSystemParametersInfo(
    IN     UINT  uiAction,
    IN     UINT  uiParam,
    IN OUT PVOID pvParam,
    IN     UINT  fWinIni
);

VOID
VEAPI
SysParamGetScreenSize(
    OUT PULONG OutWidth  OPTIONAL,
    OUT PULONG OutHeight OPTIONAL
);

/* EOF */