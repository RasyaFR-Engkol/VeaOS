/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : clipboard.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Clipboard
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include <veapi.h>

/* Revision History ------------------------------------------------------
 * DATE       : 14-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file clipboard.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static
PWINDOW_STATION_OBJECT
ClpGetCurrentWindowStation(VOID)
{
    PTHREADINFO pti = (PTHREADINFO)PtGetCurrentThreadVeapiThread();
    if (pti && pti->rpdesk && pti->rpdesk->ParentWinSta)
    {
        return pti->rpdesk->ParentWinSta;
    }
    return GpInteractiveWindowStation;
}

static 
VOID
ClpFreeAllEntriesLocked(IN PWINDOW_STATION_OBJECT WinSta)
{
    for (ULONG i = 0; i < CLIP_MAX_ENTRIES; i++)
    {
        if (WinSta->ClipEntries[i].Used)
        {
            if (WinSta->ClipEntries[i].Data != NULL)
            {
                WND_POOL_FREE(WinSta->ClipEntries[i].Data);
            }
            RtlZeroMemory(&WinSta->ClipEntries[i], sizeof(CLIPBOARD_ENTRY));
        }
    }
}

/* PUBLIC *****************************************************************/

BOOLEAN
VEAPI
VeaUserOpenClipboard(
    IN HWND hWndNewOwner
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta)
    {
        return FALSE;
    }

    PEPROCESS CurProc = (PEPROCESS)PtGetCurrentProcess();

    if (hWndNewOwner != NULL)
    {
        PWND_OBJECT Wnd = WndLookupHandle(hWndNewOwner);
        if (!Wnd)
        {
            return FALSE;
        }
        if (Wnd->OwnerProcess != CurProc)
        {
            WndDereference(Wnd);
            return FALSE;
        }
        WndDereference(Wnd);
    }

    UlAcquireFastMutex(&WinSta->ClipLock);

    if (WinSta->ClipIsOpen)
    {
        if (WinSta->ClipOpenProcess != CurProc || WinSta->ClipOpenWindow != hWndNewOwner)
        {
            UlReleaseFastMutex(&WinSta->ClipLock);
            return FALSE;
        }
        UlReleaseFastMutex(&WinSta->ClipLock);
        return TRUE;
    }

    WinSta->ClipIsOpen      = TRUE;
    WinSta->ClipOpenWindow  = hWndNewOwner;
    WinSta->ClipOpenProcess = CurProc;

    UlReleaseFastMutex(&WinSta->ClipLock);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserCloseClipboard(
    VOID
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta)
    {
        return FALSE;
    }

    PEPROCESS CurProc = (PEPROCESS)PtGetCurrentProcess();

    UlAcquireFastMutex(&WinSta->ClipLock);

    if (!WinSta->ClipIsOpen || WinSta->ClipOpenProcess != CurProc)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return FALSE;
    }

    WinSta->ClipIsOpen      = FALSE;
    WinSta->ClipOpenWindow  = NULL;
    WinSta->ClipOpenProcess = NULL;

    UlReleaseFastMutex(&WinSta->ClipLock);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserEmptyClipboard(
    VOID
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta)
    {
        return FALSE;
    }

    PEPROCESS CurProc = (PEPROCESS)PtGetCurrentProcess();

    UlAcquireFastMutex(&WinSta->ClipLock);

    if (!WinSta->ClipIsOpen || WinSta->ClipOpenProcess != CurProc)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return FALSE;
    }

    ClpFreeAllEntriesLocked(WinSta);
    WinSta->ClipOwnerWindow = WinSta->ClipOpenWindow;
    WinSta->ClipSequenceNumber++;

    UlReleaseFastMutex(&WinSta->ClipLock);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserSetClipboardData(
    IN UINT   uFormat,
    IN PVOID  UserData,
    IN SIZE_T Size
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta || uFormat == 0 || UserData == NULL || Size == 0 || Size > CLIP_MAX_DATA_SIZE)
    {
        return FALSE;
    }

    BOOLEAN IsUser = (KeGetPreviousMode() == UserMode);
    if (IsUser)
    {
        if ((ULONG_PTR)UserData >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            ((ULONG_PTR)UserData + Size) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return FALSE;
        }
    }

    PVOID KernelBuf = WND_POOL_ALLOC(Size);
    if (!KernelBuf)
    {
        return FALSE;
    }

    if (IsUser)
    {
        _VEA_TRY
        {
            RtlCopyMemory(KernelBuf, UserData, Size);
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            WND_POOL_FREE(KernelBuf);
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(KernelBuf, UserData, Size);
    }

    PEPROCESS CurProc = (PEPROCESS)PtGetCurrentProcess();
    UlAcquireFastMutex(&WinSta->ClipLock);

    if (!WinSta->ClipIsOpen || WinSta->ClipOpenProcess != CurProc)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        WND_POOL_FREE(KernelBuf);
        return FALSE;
    }

    PCLIPBOARD_ENTRY TargetSlot = NULL;
    for (ULONG i = 0; i < CLIP_MAX_ENTRIES; i++)
    {
        if (WinSta->ClipEntries[i].Used && WinSta->ClipEntries[i].Format == uFormat)
        {
            TargetSlot = &WinSta->ClipEntries[i];
            break;
        }
        if (!WinSta->ClipEntries[i].Used && TargetSlot == NULL)
        {
            TargetSlot = &WinSta->ClipEntries[i];
        }
    }

    if (!TargetSlot)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        WND_POOL_FREE(KernelBuf);
        return FALSE;
    }

    if (TargetSlot->Used && TargetSlot->Data != NULL)
    {
        WND_POOL_FREE(TargetSlot->Data);
    }

    TargetSlot->Used   = TRUE;
    TargetSlot->Format = uFormat;
    TargetSlot->Data   = KernelBuf;
    TargetSlot->Size   = Size;
    WinSta->ClipSequenceNumber++;

    UlReleaseFastMutex(&WinSta->ClipLock);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserGetClipboardData(
    IN  UINT    uFormat,
    OUT PVOID   UserOutBuf,
    IN  SIZE_T  BufSize,
    OUT PSIZE_T OutDataSize
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta)
    {
        return FALSE;
    }

    BOOLEAN IsUser = (KeGetPreviousMode() == UserMode);
    if (OutDataSize != NULL && IsUser)
    {
        if ((ULONG_PTR)OutDataSize >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            ((ULONG_PTR)OutDataSize + sizeof(SIZE_T)) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            return FALSE;
        }
    }

    PEPROCESS CurProc = (PEPROCESS)PtGetCurrentProcess();
    UlAcquireFastMutex(&WinSta->ClipLock);

    if (!WinSta->ClipIsOpen || WinSta->ClipOpenProcess != CurProc)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return FALSE;
    }

    PCLIPBOARD_ENTRY Found = NULL;
    for (ULONG i = 0; i < CLIP_MAX_ENTRIES; i++)
    {
        if (WinSta->ClipEntries[i].Used && WinSta->ClipEntries[i].Format == uFormat)
        {
            Found = &WinSta->ClipEntries[i];
            break;
        }
    }

    if (!Found)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return FALSE;
    }

    SIZE_T Needed = Found->Size;

    if (OutDataSize != NULL)
    {
        if (IsUser)
        {
            _VEA_TRY
            {
                *OutDataSize = Needed;
            }
            _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
            {
                UlReleaseFastMutex(&WinSta->ClipLock);
                return FALSE;
            }
            _VEA_END
        }
        else
        {
            *OutDataSize = Needed;
        }
    }

    if (UserOutBuf == NULL)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return TRUE;
    }

    if (BufSize < Needed)
    {
        UlReleaseFastMutex(&WinSta->ClipLock);
        return FALSE;
    }

    if (IsUser)
    {
        if ((ULONG_PTR)UserOutBuf >= (ULONG_PTR)MM_HIGHEST_USER_ADDRESS ||
            ((ULONG_PTR)UserOutBuf + Needed) > (ULONG_PTR)MM_HIGHEST_USER_ADDRESS)
        {
            UlReleaseFastMutex(&WinSta->ClipLock);
            return FALSE;
        }

        _VEA_TRY
        {
            RtlCopyMemory(UserOutBuf, Found->Data, Needed);
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            UlReleaseFastMutex(&WinSta->ClipLock);
            return FALSE;
        }
        _VEA_END
    }
    else
    {
        RtlCopyMemory(UserOutBuf, Found->Data, Needed);
    }

    UlReleaseFastMutex(&WinSta->ClipLock);
    return TRUE;
}

BOOLEAN
VEAPI
VeaUserIsClipboardFormatAvailable(
    IN UINT uFormat
)
{
    PWINDOW_STATION_OBJECT WinSta = ClpGetCurrentWindowStation();
    if (!WinSta)
    {
        return FALSE;
    }

    UlAcquireFastMutex(&WinSta->ClipLock);
    for (ULONG i = 0; i < CLIP_MAX_ENTRIES; i++)
    {
        if (WinSta->ClipEntries[i].Used && WinSta->ClipEntries[i].Format == uFormat)
        {
            UlReleaseFastMutex(&WinSta->ClipLock);
            return TRUE;
        }
    }
    UlReleaseFastMutex(&WinSta->ClipLock);
    return FALSE;
}

/* EOF */