/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sysparam.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Sysparam Implementation
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 01-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sysparam.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

SYSTEM_PARAMETERS_INFO gSysParams;

/* PRIVATE ****************************************************************/

static BOOLEAN
SysParamCopyFromUser(
    OUT PVOID   DstKernel,
    IN  PVOID   SrcUser,
    IN  ULONG   Size,
    IN  BOOLEAN UserModeCaller
)
{
    if (!DstKernel || !SrcUser || Size == 0)
    {
        return FALSE;
    }

    if (!UserModeCaller)
    {
        RtlCopyMemory(DstKernel, SrcUser, Size);
        return TRUE;
    }

    _VEA_TRY
    {
        ProbeForRead(SrcUser, Size, sizeof(UCHAR));
        RtlCopyMemory(DstKernel, SrcUser, Size);
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    _VEA_END;

    return TRUE;
}

static BOOLEAN
SysParamCopyToUser(
    OUT PVOID   DstUser,
    IN  PVOID   SrcKernel,
    IN  ULONG   Size,
    IN  BOOLEAN UserModeCaller
)
{
    if (!DstUser || !SrcKernel || Size == 0)
    {
        return FALSE;
    }

    if (!UserModeCaller)
    {
        RtlCopyMemory(DstUser, SrcKernel, Size);
        return TRUE;
    }

    _VEA_TRY
    {
        ProbeForWrite(DstUser, Size, sizeof(UCHAR));
        RtlCopyMemory(DstUser, SrcKernel, Size);
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    _VEA_END;

    return TRUE;
}

static BOOLEAN
SysParamCopyStringFromUser(
    OUT PCHAR   DstKernel,
    IN  ULONG   DstCapacity,
    IN  PCSTR   SrcUser,
    IN  BOOLEAN UserModeCaller
)
{
    ULONG i = 0;

    if (!DstKernel || DstCapacity == 0)
    {
        return FALSE;
    }

    RtlZeroMemory(DstKernel, DstCapacity);

    if (SrcUser == NULL)
    {
        return TRUE; /* String kosong = matikan wallpaper */
    }

    if (!UserModeCaller)
    {
        while (i < (DstCapacity - 1) && SrcUser[i] != '\0')
        {
            DstKernel[i] = SrcUser[i];
            i++;
        }
        DstKernel[i] = '\0';
        return TRUE;
    }

    _VEA_TRY
    {
        while (i < (DstCapacity - 1))
        {
            ProbeForRead((PVOID)(SrcUser + i), 1, sizeof(UCHAR));
            if (SrcUser[i] == '\0')
            {
                break;
            }
            DstKernel[i] = SrcUser[i];
            i++;
        }
        DstKernel[i] = '\0';
    }
    _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    _VEA_END;

    return TRUE;
}

/* PUBLIC *****************************************************************/

VOID
VEAPI
SysParamInitialize(VOID)
{
    HANDLE hWallKey;
    ULONG ScrW = 0;
    ULONG ScrH = 0;
    VEASTATUS Status;

    EngQueryPrimaryDisplaySize(&ScrW, &ScrH);
    if (ScrW == 0) ScrW = 800;
    if (ScrH == 0) ScrH = 600;

    RtlZeroMemory(&gSysParams, sizeof(SYSTEM_PARAMETERS_INFO));
    KsInitializeSpinlock(&gSysParams.Lock);

    gSysParams.ScreenWidth  = ScrW;
    gSysParams.ScreenHeight = ScrH;
    gSysParams.WallpaperPath[0] = '\0';
    gSysParams.WallpaperStyle = WPSTYLE_STRETCH;

    // TODO:
    // Read from HKCU instead of HKLM/SOFTWARE

    Status = Reg_OpenKey(VEAPI_WALLPAPER_DEFAULT_REG_PATH, KEY_QUERY_VALUE, &hWallKey);
    if (VEA_SUCCESS(Status))
    {
        Reg_QueryString(
            hWallKey,
            VEAPI_WALLPAPER_DEFAULT_VALUE_NAME,
            gSysParams.WallpaperPath,
            sizeof(gSysParams.WallpaperPath)
        );
        Reg_QueryDword(
            hWallKey,
            "WallpaperStyle",
            &gSysParams.WallpaperStyle
        );
        Reg_CloseKey(hWallKey);

        DPRINT("[SYSPARAM] WP Path found: %s. Style: %d\n", gSysParams.WallpaperPath, gSysParams.WallpaperStyle);
    }
    else
    {
        DPRINT("[SYSPARAM] WP Path not found: 0x%x\n", Status);
    }

    gSysParams.DesktopColor          = RGB(0, 78, 152);
    gSysParams.FontSmoothing         = TRUE;

    gSysParams.WorkArea.left         = 0;
    gSysParams.WorkArea.top          = 0;
    gSysParams.WorkArea.right        = (LONG)ScrW;
    gSysParams.WorkArea.bottom       = (LONG)ScrH;

    /* Window & Icon Metrics */
    gSysParams.BorderWidth           = WND_BORDER_WIDTH;
    gSysParams.BorderHeight          = WND_BORDER_WIDTH;
    gSysParams.CaptionWidth          = 18;
    gSysParams.CaptionHeight         = WND_TITLEBAR_HEIGHT;
    gSysParams.ScrollWidth           = 16;
    gSysParams.ScrollHeight          = 16;
    gSysParams.MenuWidth             = 18;
    gSysParams.MenuHeight            = 19;
    gSysParams.IconHorizontalSpacing = 75;
    gSysParams.IconVerticalSpacing   = 75;
    gSysParams.IconTitleWrap         = TRUE;

    /* Visual Effects */
    gSysParams.DragFullWindows       = TRUE;
    gSysParams.DropShadow            = TRUE;
    gSysParams.FlatMenus             = TRUE;

    /* Input & Caret */
    gSysParams.MouseSpeed            = 10;
    gSysParams.MouseThreshold1       = 6;
    gSysParams.MouseThreshold2       = 10;
    gSysParams.DoubleClickWidth      = 4;
    gSysParams.DoubleClickHeight     = 4;
    gSysParams.DoubleClickTime       = 500;
    gSysParams.WheelScrollLines      = 3;
    gSysParams.SwapMouseButtons      = FALSE;

    gSysParams.KeyboardDelay         = 1;
    gSysParams.KeyboardSpeed         = 31;
    gSysParams.CaretBlinkTime        = 530;
    gSysParams.CaretWidth            = 1;

    /* Audio & Screensaver */
    gSysParams.BeepEnabled           = TRUE;
    gSysParams.ScreenSaveActive      = FALSE;
    gSysParams.ScreenSaveTimeOut     = 600;

    /* Default System Colors (Luna / Classic mix) */
    gSysParams.SysColors[COLOR_DESKTOP]         = gSysParams.DesktopColor;
    gSysParams.SysColors[COLOR_ACTIVECAPTION]   = RGB(0, 84, 227);
    gSysParams.SysColors[COLOR_INACTIVECAPTION] = RGB(122, 150, 223);
    gSysParams.SysColors[COLOR_MENU]            = RGB(255, 255, 255);
    gSysParams.SysColors[COLOR_WINDOW]          = RGB(255, 255, 255);
    gSysParams.SysColors[COLOR_WINDOWFRAME]     = RGB(0, 0, 0);
    gSysParams.SysColors[COLOR_MENUTEXT]        = RGB(0, 0, 0);
    gSysParams.SysColors[COLOR_WINDOWTEXT]      = RGB(0, 0, 0);
    gSysParams.SysColors[COLOR_CAPTIONTEXT]     = RGB(255, 255, 255);
    gSysParams.SysColors[COLOR_BTNFACE]         = RGB(236, 233, 216);
    gSysParams.SysColors[COLOR_BTNSHADOW]       = RGB(172, 168, 153);
    gSysParams.SysColors[COLOR_BTNHIGHLIGHT]    = RGB(255, 255, 255);
    gSysParams.SysColors[COLOR_HIGHLIGHT]       = RGB(49, 106, 197);
    gSysParams.SysColors[COLOR_HIGHLIGHTTEXT]   = RGB(255, 255, 255);

    gSysParams.Initialized = TRUE;
}

BOOLEAN
VEAPI
SysParamRetrieveInfo(
    IN  UINT    uiAction,
    IN  UINT    uiParam,
    OUT PVOID   pvParam,
    IN  BOOLEAN UserModeCaller
)
/*++

Routine Description:

    Reads the requested system parameter from gSysParams under spinlock
    protection and safely copies the result to the caller's output buffer.

--*/
{
    KIRQL OldIrql;

    if (!gSysParams.Initialized)
    {
        SysParamInitialize();
    }

    switch (uiAction)
    {
        case SPI_GETDESKWALLPAPER:
        {
            CHAR LocalPath[MAX_PATH];
            ULONG Len = 0;
            ULONG CopyLen;

            if (!pvParam || uiParam == 0)
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            RtlCopyMemory(LocalPath, gSysParams.WallpaperPath, sizeof(LocalPath));
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);

            while (Len < (MAX_PATH - 1) && LocalPath[Len] != '\0')
            {
                Len++;
            }

            CopyLen = (Len < (uiParam - 1)) ? Len : (uiParam - 1);
            LocalPath[CopyLen] = '\0';

            return SysParamCopyToUser(pvParam, LocalPath, CopyLen + 1, UserModeCaller);
        }

        case SPI_GETWORKAREA:
        {
            RECT LocalRect;

            if (!pvParam)
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            LocalRect = gSysParams.WorkArea;
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);

            return SysParamCopyToUser(pvParam, &LocalRect, sizeof(RECT), UserModeCaller);
        }

        case SPI_GETBORDER:
        case SPI_GETDRAGFULLWINDOWS:
        case SPI_GETDROPSHADOW:
        case SPI_GETFLATMENU:
        case SPI_GETFONTSMOOTHING:
        case SPI_GETBEEP:
        case SPI_GETSCREENSAVEACTIVE:
        case SPI_GETKEYBOARDDELAY:
        case SPI_GETMOUSESPEED:
        {
            INT Val = 0;

            if (!pvParam)
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            switch (uiAction)
            {
                case SPI_GETBORDER:          Val = gSysParams.BorderWidth;         break;
                case SPI_GETDRAGFULLWINDOWS: Val = gSysParams.DragFullWindows ? 1 : 0; break;
                case SPI_GETDROPSHADOW:      Val = gSysParams.DropShadow ? 1 : 0;  break;
                case SPI_GETFLATMENU:        Val = gSysParams.FlatMenus ? 1 : 0;   break;
                case SPI_GETFONTSMOOTHING:   Val = gSysParams.FontSmoothing ? 1 : 0; break;
                case SPI_GETBEEP:            Val = gSysParams.BeepEnabled ? 1 : 0; break;
                case SPI_GETSCREENSAVEACTIVE:Val = gSysParams.ScreenSaveActive ? 1 : 0; break;
                case SPI_GETKEYBOARDDELAY:   Val = gSysParams.KeyboardDelay;       break;
                case SPI_GETMOUSESPEED:      Val = gSysParams.MouseSpeed;          break;
            }
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);

            return SysParamCopyToUser(pvParam, &Val, sizeof(INT), UserModeCaller);
        }

        case SPI_GETDOUBLECLKTIME:
        case SPI_GETWHEELSCROLLLINES:
        case SPI_GETKEYBOARDSPEED:
        case SPI_GETCARETWIDTH:
        case SPI_GETSCREENSAVETIMEOUT:
        {
            ULONG Val = 0;

            if (!pvParam)
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            switch (uiAction)
            {
                case SPI_GETDOUBLECLKTIME:    Val = gSysParams.DoubleClickTime;   break;
                case SPI_GETWHEELSCROLLLINES: Val = gSysParams.WheelScrollLines;  break;
                case SPI_GETKEYBOARDSPEED:    Val = gSysParams.KeyboardSpeed;     break;
                case SPI_GETCARETWIDTH:       Val = gSysParams.CaretWidth;        break;
                case SPI_GETSCREENSAVETIMEOUT:Val = gSysParams.ScreenSaveTimeOut; break;
            }
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);

            return SysParamCopyToUser(pvParam, &Val, sizeof(ULONG), UserModeCaller);
        }

        default:
            return FALSE;
    }
}

BOOLEAN
VEAPI
SysParamWriteInfo(
    IN UINT    uiAction,
    IN UINT    uiParam,
    IN PVOID   pvParam,
    IN UINT    fWinIni,
    IN BOOLEAN UserModeCaller
)
/*++

Routine Description:

    Validates and writes new system parameter values into gSysParams, and
    persists supported settings to VeaKey when SPIF_UPDATEINIFILE is set.

--*/
{
    KIRQL OldIrql;

    if (!gSysParams.Initialized)
    {
        SysParamInitialize();
    }

    switch (uiAction)
    {
        case SPI_SETDESKWALLPAPER:
        {
            CHAR LocalPath[MAX_PATH];

            if (!SysParamCopyStringFromUser(LocalPath, sizeof(LocalPath), (PCSTR)pvParam, UserModeCaller))
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            RtlCopyMemory(gSysParams.WallpaperPath, LocalPath, sizeof(LocalPath));
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);

            if (fWinIni & SPIF_UPDATEINIFILE)
            {
                HANDLE hWallKey = NULL;
                if (VEA_SUCCESS(Reg_CreateKey(VEAPI_WALLPAPER_DEFAULT_REG_PATH, KEY_SET_VALUE, &hWallKey, NULL)))
                {
                    Reg_SetString(hWallKey, VEAPI_WALLPAPER_DEFAULT_VALUE_NAME, LocalPath, TRUE);
                    Reg_CloseKey(hWallKey);
                }
            }
            return TRUE;
        }

        case SPI_SETWORKAREA:
        {
            RECT LocalRect;

            if (!SysParamCopyFromUser(&LocalRect, pvParam, sizeof(RECT), UserModeCaller))
            {
                return FALSE;
            }

            if (LocalRect.right <= LocalRect.left || LocalRect.bottom <= LocalRect.top)
            {
                return FALSE;
            }

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            gSysParams.WorkArea = LocalRect;
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);
            return TRUE;
        }

        /* Parameter yang nilai barunya dikirim lewat uiParam (BOOL / INT / UINT) */
        case SPI_SETBORDER:
        case SPI_SETDRAGFULLWINDOWS:
        case SPI_SETDROPSHADOW:
        case SPI_SETFLATMENU:
        case SPI_SETFONTSMOOTHING:
        case SPI_SETBEEP:
        case SPI_SETSCREENSAVEACTIVE:
        case SPI_SETSCREENSAVETIMEOUT:
        case SPI_SETDOUBLECLKTIME:
        case SPI_SETDOUBLECLKWIDTH:
        case SPI_SETDOUBLECLKHEIGHT:
        case SPI_SETMOUSEBUTTONSWAP:
        case SPI_SETWHEELSCROLLLINES:
        case SPI_SETKEYBOARDDELAY:
        case SPI_SETKEYBOARDSPEED:
        case SPI_SETCARETWIDTH:
        {
            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            switch (uiAction)
            {
                case SPI_SETBORDER:
                    gSysParams.BorderWidth  = (uiParam > 0) ? (INT)uiParam : 1;
                    gSysParams.BorderHeight = gSysParams.BorderWidth;
                    break;
                case SPI_SETDRAGFULLWINDOWS:
                    gSysParams.DragFullWindows = (uiParam != 0);
                    break;
                case SPI_SETDROPSHADOW:
                    gSysParams.DropShadow = (uiParam != 0);
                    break;
                case SPI_SETFLATMENU:
                    gSysParams.FlatMenus = (uiParam != 0);
                    break;
                case SPI_SETFONTSMOOTHING:
                    gSysParams.FontSmoothing = (uiParam != 0);
                    break;
                case SPI_SETBEEP:
                    gSysParams.BeepEnabled = (uiParam != 0);
                    break;
                case SPI_SETSCREENSAVEACTIVE:
                    gSysParams.ScreenSaveActive = (uiParam != 0);
                    break;
                case SPI_SETSCREENSAVETIMEOUT:
                    gSysParams.ScreenSaveTimeOut = (ULONG)uiParam;
                    break;
                case SPI_SETDOUBLECLKTIME:
                    gSysParams.DoubleClickTime = (ULONG)uiParam;
                    break;
                case SPI_SETDOUBLECLKWIDTH:
                    gSysParams.DoubleClickWidth = (INT)uiParam;
                    break;
                case SPI_SETDOUBLECLKHEIGHT:
                    gSysParams.DoubleClickHeight = (INT)uiParam;
                    break;
                case SPI_SETMOUSEBUTTONSWAP:
                    gSysParams.SwapMouseButtons = (uiParam != 0);
                    break;
                case SPI_SETWHEELSCROLLLINES:
                    gSysParams.WheelScrollLines = (ULONG)uiParam;
                    break;
                case SPI_SETKEYBOARDDELAY:
                    gSysParams.KeyboardDelay = (INT)uiParam;
                    break;
                case SPI_SETKEYBOARDSPEED:
                    gSysParams.KeyboardSpeed = (ULONG)uiParam;
                    break;
                case SPI_SETCARETWIDTH:
                    gSysParams.CaretWidth = (uiParam > 0) ? (ULONG)uiParam : 1;
                    break;
            }
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);
            return TRUE;
        }

        /* SPI_SETMOUSESPEED di Win32 melewatkan nilai 1..20 melalui pvParam (INT_PTR) */
        case SPI_SETMOUSESPEED:
        {
            INT Speed = (INT)(INT_PTR)pvParam;
            if (Speed < 1)  Speed = 1;
            if (Speed > 20) Speed = 20;

            KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
            gSysParams.MouseSpeed = Speed;
            KsReleaseSpinLock(&gSysParams.Lock, OldIrql);
            return TRUE;
        }

        default:
            return FALSE;
    }
}

BOOLEAN
VEAPI
SysParamDoAction(
    IN     UINT    uiAction,
    IN     UINT    uiParam,
    IN OUT PVOID   pvParam,
    IN     UINT    fWinIni,
    IN     BOOLEAN UserModeCaller
)
/*++

Routine Description:

    Dispatches a SystemParametersInfo request to either SysParamRetrieveInfo
    (Read) or SysParamWriteInfo (Write), and broadcasts WM_SETTINGCHANGE
    when requested on successful write operations.

--*/
{
    BOOLEAN IsWrite = FALSE;
    BOOLEAN Result;

    switch (uiAction)
    {
        /* Read Operations (R) */
        case SPI_GETBEEP:
        case SPI_GETBORDER:
        case SPI_GETKEYBOARDSPEED:
        case SPI_GETSCREENSAVETIMEOUT:
        case SPI_GETSCREENSAVEACTIVE:
        case SPI_GETKEYBOARDDELAY:
        case SPI_GETDOUBLECLKTIME:
        case SPI_GETDRAGFULLWINDOWS:
        case SPI_GETWORKAREA:
        case SPI_GETFONTSMOOTHING:
        case SPI_GETWHEELSCROLLLINES:
        case SPI_GETMOUSESPEED:
        case SPI_GETDESKWALLPAPER:
        case SPI_GETFLATMENU:
        case SPI_GETDROPSHADOW:
        case SPI_GETCARETWIDTH:
            IsWrite = FALSE;
            break;

        /* Write Operations (W) */
        case SPI_SETBEEP:
        case SPI_SETBORDER:
        case SPI_SETKEYBOARDSPEED:
        case SPI_SETSCREENSAVETIMEOUT:
        case SPI_SETSCREENSAVEACTIVE:
        case SPI_SETDESKWALLPAPER:
        case SPI_SETKEYBOARDDELAY:
        case SPI_SETDOUBLECLKWIDTH:
        case SPI_SETDOUBLECLKHEIGHT:
        case SPI_SETDOUBLECLKTIME:
        case SPI_SETMOUSEBUTTONSWAP:
        case SPI_SETDRAGFULLWINDOWS:
        case SPI_SETWORKAREA:
        case SPI_SETFONTSMOOTHING:
        case SPI_SETWHEELSCROLLLINES:
        case SPI_SETMOUSESPEED:
        case SPI_SETFLATMENU:
        case SPI_SETDROPSHADOW:
        case SPI_SETCARETWIDTH:
            IsWrite = TRUE;
            break;

        default:
            return FALSE;
    }

    if (!IsWrite)
    {
        return SysParamRetrieveInfo(uiAction, uiParam, pvParam, UserModeCaller);
    }

    Result = SysParamWriteInfo(uiAction, uiParam, pvParam, fWinIni, UserModeCaller);
    if (Result && (fWinIni & SPIF_SENDCHANGE))
    {
        VeaUserPostMessage(HWND_BROADCAST, WM_SETTINGCHANGE, (WPARAM)uiAction, 0);
    }

    return Result;
}

VOID
VEAPI
SysParamGetScreenSize(
    OUT PULONG OutWidth  OPTIONAL,
    OUT PULONG OutHeight OPTIONAL
)
{
    KIRQL OldIrql;

    if (!gSysParams.Initialized)
    {
        SysParamInitialize();
    }

    KsAcquireSpinLock(&gSysParams.Lock, &OldIrql);
    if (OutWidth)  *OutWidth  = gSysParams.ScreenWidth;
    if (OutHeight) *OutHeight = gSysParams.ScreenHeight;
    KsReleaseSpinLock(&gSysParams.Lock, OldIrql);
}

BOOLEAN
VEAPI
VeaUserSystemParametersInfo(
    IN     UINT  uiAction,
    IN     UINT  uiParam,
    IN OUT PVOID pvParam,
    IN     UINT  fWinIni
)
/*++

Routine Description:

    System call entry point implementing Win32 SystemParametersInfoA.

--*/
{
    BOOLEAN UserModeCaller = (KeGetPreviousMode() == UserMode);
    return SysParamDoAction(uiAction, uiParam, pvParam, fWinIni, UserModeCaller);
}

/* EOF */