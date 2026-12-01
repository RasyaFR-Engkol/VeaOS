/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : api.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : API for Kernelapi
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <kernelapi_priv.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file api.c
 * --------------------------------------------------------------------- */

/* PUBLIC *****************************************************************/

//
// API for TIME
//

ULONGLONG
VEAPI
GetTickCount64(VOID)
{
    CONST KUSER_SHARED_DATA *SharedData = UserSharedData;
    ULONG High;
    ULONG Low;

    do
    {
        High = (ULONG)SharedData->TickCount.High1Time;
        Low  = SharedData->TickCount.LowPart;
    }
    while (High != (ULONG)SharedData->TickCount.High2Time);

    /* Konversi (TickCount * TickCountMultiplier) >> 24 ke milidetik tanpa overflow */
    return ((((ULONGLONG)Low * SharedData->TickCountMultiplier) >> 24) +
            (((ULONGLONG)High * SharedData->TickCountMultiplier) << 8));
}

ULONG
VEAPI
GetTickCount(VOID)
{
    return (ULONG)GetTickCount64();
}

VOID
VEAPI
GetSystemTimeAsFileTime(
    OUT LPFILETIME lpSystemTimeAsFileTime
)
{
    LARGE_INTEGER SystemTime;

    if (lpSystemTimeAsFileTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    lpSystemTimeAsFileTime->dwLowDateTime  = SystemTime.LowPart;
    lpSystemTimeAsFileTime->dwHighDateTime = (ULONG)SystemTime.HighPart;
}

VOID
VEAPI
GetSystemTime(
    OUT LPSYSTEMTIME lpSystemTime
)
{
    LARGE_INTEGER SystemTime;
    TIME_FIELDS TimeFields;

    if (lpSystemTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    RtlTimeToTimeFields(&SystemTime, &TimeFields);

    /* Mapping eksplisit karena urutan field SYSTEMTIME != TIME_FIELDS */
    lpSystemTime->wYear         = (USHORT)TimeFields.Year;
    lpSystemTime->wMonth        = (USHORT)TimeFields.Month;
    lpSystemTime->wDayOfWeek    = (USHORT)TimeFields.Weekday;
    lpSystemTime->wDay          = (USHORT)TimeFields.Day;
    lpSystemTime->wHour         = (USHORT)TimeFields.Hour;
    lpSystemTime->wMinute       = (USHORT)TimeFields.Minute;
    lpSystemTime->wSecond       = (USHORT)TimeFields.Second;
    lpSystemTime->wMilliseconds = (USHORT)TimeFields.Milliseconds;
}

VOID
VEAPI
GetLocalTime(
    OUT LPSYSTEMTIME lpLocalTime
)
{
    LARGE_INTEGER SystemTime, LocalTime;
    TIME_FIELDS TimeFields;

    if (lpLocalTime == NULL)
    {
        return;
    }

    VeaQuerySystemTime(&SystemTime);
    RtlSystemTimeToLocalTime(&SystemTime, &LocalTime);
    RtlTimeToTimeFields(&LocalTime, &TimeFields);

    lpLocalTime->wYear         = (USHORT)TimeFields.Year;
    lpLocalTime->wMonth        = (USHORT)TimeFields.Month;
    lpLocalTime->wDayOfWeek    = (USHORT)TimeFields.Weekday;
    lpLocalTime->wDay          = (USHORT)TimeFields.Day;
    lpLocalTime->wHour         = (USHORT)TimeFields.Hour;
    lpLocalTime->wMinute       = (USHORT)TimeFields.Minute;
    lpLocalTime->wSecond       = (USHORT)TimeFields.Second;
    lpLocalTime->wMilliseconds = (USHORT)TimeFields.Milliseconds;
}

/* EOF */