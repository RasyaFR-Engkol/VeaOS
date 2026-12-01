/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : time.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : Ul Time
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <veakrnl.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file time.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

ULONG UlTimeZoneId = TIME_ZONE_ID_UNKNOWN;
LARGE_INTEGER UlTimeZoneBias = { 0 };
ULONG UlLastTimeZoneBias = 0xFFFFFFFF;
TIME_ZONE_INFORMATION UlTimeZoneInfo = { 0 };
LARGE_INTEGER KsBootTime = { 0 };
LONGLONG KsBootTimeBias = 0;
BOOLEAN UlRealTimeIsUniversal = FALSE; 
ULONG UlAltTimeZoneBias = 0;

/* PRIVATE ****************************************************************/

static VOID
UlpReadRegistryString(
    IN HANDLE KeyHandle,
    IN PCSTR ValueName,
    OUT PCHAR DestBuffer,
    IN ULONG MaxBytes
)
{
    ANSI_STRING ValName;
    ULONG ValType = 0, ResultLen = 0;

    if (DestBuffer == NULL || MaxBytes == 0)
    {
        return;
    }

    RtlInitAnsiString(&ValName, (PCHAR)ValueName);
    RtlZeroMemory(DestBuffer, MaxBytes);

    VeaQueryValueKey(KeyHandle,
                     &ValName,
                     &ValType,
                     DestBuffer,
                     MaxBytes - 1,
                     &ResultLen);
    DestBuffer[MaxBytes - 1] = '\0';
}

static VOID
UlpReadRegistryCutoverDate(
    IN HANDLE KeyHandle,
    IN PCSTR ValueName,
    OUT PTIME_FIELDS CutoverFields
)
{
    ANSI_STRING ValName;
    RTL_SYSTEM_TIME SysTime;
    ULONG ValType = 0, ResultLen = 0;

    RtlInitAnsiString(&ValName, (PCHAR)ValueName);
    RtlZeroMemory(&SysTime, sizeof(SysTime));

    /* Hanya salin jika REG_BINARY berisi 16 byte penuh (abaikan jika 0 byte) */
    if (VEA_SUCCESS(VeaQueryValueKey(KeyHandle, &ValName, &ValType,
                                     &SysTime, sizeof(SysTime), &ResultLen)) &&
        ResultLen >= sizeof(RTL_SYSTEM_TIME))
    {
        CutoverFields->Year         = (SHORT)SysTime.wYear;
        CutoverFields->Month        = (SHORT)SysTime.wMonth;
        CutoverFields->Weekday      = (SHORT)SysTime.wDayOfWeek;
        CutoverFields->Day          = (SHORT)SysTime.wDay;
        CutoverFields->Hour         = (SHORT)SysTime.wHour;
        CutoverFields->Minute       = (SHORT)SysTime.wMinute;
        CutoverFields->Second       = (SHORT)SysTime.wSecond;
        CutoverFields->Milliseconds = (SHORT)SysTime.wMilliseconds;
    }
}

/* PUBLIC *****************************************************************/
 
BOOLEAN
VEAPI
UlGetTimeZoneId(
    IN PLARGE_INTEGER TimeNow,
    OUT PULONG TimeZoneId,
    OUT PLARGE_INTEGER NewTimeZoneBias
)
{
    LARGE_INTEGER StandardTime;
    LARGE_INTEGER DaylightTime;
    LARGE_INTEGER LocalTimeNow = *TimeNow;

    /* Hitung bias dasar (menit -> satuan 100-ns) */
    NewTimeZoneBias->QuadPart = (LONGLONG)UlTimeZoneInfo.Bias * TICKSPERMIN;

    /* Jika wilayah tidak memakai Daylight Saving Time (misal WIB), langsung selesai */
    if (UlTimeZoneInfo.StandardDate.Month != 0 &&
        UlTimeZoneInfo.DaylightDate.Month != 0)
    {
        if (!RtlCutoverTimeToSystemTime(&UlTimeZoneInfo.StandardDate,
                                        &StandardTime,
                                        &LocalTimeNow,
                                        TRUE))
        {
            return FALSE;
        }

        if (!RtlCutoverTimeToSystemTime(&UlTimeZoneInfo.DaylightDate,
                                        &DaylightTime,
                                        &LocalTimeNow,
                                        TRUE))
        {
            return FALSE;
        }

        /* Belahan Bumi Utara (Daylight < Standard) vs Selatan (Standard < Daylight) */
        if (DaylightTime.QuadPart < StandardTime.QuadPart)
        {
            if ((LocalTimeNow.QuadPart >= DaylightTime.QuadPart) &&
                (LocalTimeNow.QuadPart < StandardTime.QuadPart))
            {
                *TimeZoneId = TIME_ZONE_ID_DAYLIGHT;
                NewTimeZoneBias->QuadPart += (LONGLONG)UlTimeZoneInfo.DaylightBias * TICKSPERMIN;
            }
            else
            {
                *TimeZoneId = TIME_ZONE_ID_STANDARD;
                NewTimeZoneBias->QuadPart += (LONGLONG)UlTimeZoneInfo.StandardBias * TICKSPERMIN;
            }
        }
        else
        {
            if ((LocalTimeNow.QuadPart >= StandardTime.QuadPart) &&
                (LocalTimeNow.QuadPart < DaylightTime.QuadPart))
            {
                *TimeZoneId = TIME_ZONE_ID_STANDARD;
                NewTimeZoneBias->QuadPart += (LONGLONG)UlTimeZoneInfo.StandardBias * TICKSPERMIN;
            }
            else
            {
                *TimeZoneId = TIME_ZONE_ID_DAYLIGHT;
                NewTimeZoneBias->QuadPart += (LONGLONG)UlTimeZoneInfo.DaylightBias * TICKSPERMIN;
            }
        }
    }
    else
    {
        *TimeZoneId = TIME_ZONE_ID_UNKNOWN;
    }

    return TRUE;
}

VEASTATUS
VEAPI
UlSetTimeZoneInformation(
    IN PTIME_ZONE_INFORMATION TimeZoneInformation
)
{
    LARGE_INTEGER SystemTime;
    LARGE_INTEGER LocalTime;
    LARGE_INTEGER NewTimeZoneBias;
    TIME_FIELDS TimeFields;

    if (TimeZoneInformation == NULL)
    {
        return STATUS_INVALID_PARAMETER;
    }

    /* 1. Simpan konfigurasi zona waktu baru ke state Executive */
    RtlCopyMemory(&UlTimeZoneInfo, TimeZoneInformation, sizeof(TIME_ZONE_INFORMATION));

    /* 2. Ambil waktu UTC saat ini dan hitung waktu lokal berdasarkan bias sebelumnya */
    SystemTime.QuadPart = (LONGLONG)KsQuerySystemTime();
    LocalTime.QuadPart  = SystemTime.QuadPart - UlLastTimeZoneBias;
    
    /* 3. Evaluasi TimeZoneId dan NewTimeZoneBias dari aturan zona waktu baru */
    if (!UlGetTimeZoneId(&LocalTime, &UlTimeZoneId, &NewTimeZoneBias))
    {
        return STATUS_INVALID_PARAMETER;
    }

    UlTimeZoneBias = NewTimeZoneBias;
    UlLastTimeZoneBias = UlTimeZoneBias.QuadPart;

    /* 4. Perbarui SharedUserData (KsSystemTime tetap UTC, hanya TimeZoneBias yang digeser) */
    if (KiUserSharedData != NULL)
    {
        KsWriteSystemTime((PKSYSTEM_TIME)&KiUserSharedData->TimeZoneBias, (ULONGLONG)UlTimeZoneBias.QuadPart);
        KiUserSharedData->TimeZoneId = UlTimeZoneId;
    }

    /* 5. Sinkronkan jam lokal baru ke CMOS RTC agar saat boot berikutnya tetap konsisten */
    LocalTime.QuadPart = SystemTime.QuadPart - UlTimeZoneBias.QuadPart;
    RtlTimeToTimeFields(&LocalTime, &TimeFields);
    HctSetRealTimeClock(&TimeFields);

    return STATUS_SUCCESS;
}

BOOLEAN
VEAPI
UlRefreshTimeZoneInformation(
    IN PLARGE_INTEGER CurrentBootTime
)
{
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING KeyPath, ValName;
    HANDLE TzKey = NULL;
    LARGE_INTEGER NewTimeZoneBias, OldTimeZoneBias;
    ULONG ValType = 0, ResultLen = 0, DwordVal = 0;
    VEASTATUS Status;
    BOOLEAN HadValidBias = (UlLastTimeZoneBias != 0xFFFFFFFF);

    OldTimeZoneBias = UlTimeZoneBias;
    RtlZeroMemory(&UlTimeZoneInfo, sizeof(UlTimeZoneInfo));

    RtlInitAnsiString(&KeyPath, "/REGISTRY/MACHINE/SYSTEM/CurrentControlSet/Control/TimeZoneInformation");
    RtlZeroMemory(&ObjAttr, sizeof(ObjAttr));
    ObjAttr.ObjectName = &KeyPath;

    Status = VeaOpenVeaKey(&TzKey, KEY_READ, &ObjAttr);
    if (!VEA_SUCCESS(Status))
    {
        RtlInitAnsiString(&KeyPath, "/REGISTRY/MACHINE/SYSTEM/ControlSet001/Control/TimeZoneInformation");
        Status = VeaOpenVeaKey(&TzKey, KEY_READ, &ObjAttr);
    }

    if (VEA_SUCCESS(Status))
    {
        RtlInitAnsiString(&ValName, "Bias");
        if (VEA_SUCCESS(VeaQueryValueKey(TzKey, &ValName, &ValType, &DwordVal, sizeof(ULONG), &ResultLen)) &&
            ResultLen == sizeof(ULONG))
        {
            UlTimeZoneInfo.Bias = (LONG)DwordVal;
        }

        RtlInitAnsiString(&ValName, "StandardBias");
        if (VEA_SUCCESS(VeaQueryValueKey(TzKey, &ValName, &ValType, &DwordVal, sizeof(ULONG), &ResultLen)) &&
            ResultLen == sizeof(ULONG))
        {
            UlTimeZoneInfo.StandardBias = (LONG)DwordVal;
        }

        RtlInitAnsiString(&ValName, "DaylightBias");
        if (VEA_SUCCESS(VeaQueryValueKey(TzKey, &ValName, &ValType, &DwordVal, sizeof(ULONG), &ResultLen)) &&
            ResultLen == sizeof(ULONG))
        {
            UlTimeZoneInfo.DaylightBias = (LONG)DwordVal;
        }

        UlpReadRegistryString(TzKey, "StandardName", UlTimeZoneInfo.StandardName, sizeof(UlTimeZoneInfo.StandardName));
        UlpReadRegistryString(TzKey, "DaylightName", UlTimeZoneInfo.DaylightName, sizeof(UlTimeZoneInfo.DaylightName));
        UlpReadRegistryCutoverDate(TzKey, "StandardStart", &UlTimeZoneInfo.StandardDate);
        UlpReadRegistryCutoverDate(TzKey, "DaylightStart", &UlTimeZoneInfo.DaylightDate);

        VeaClose(TzKey);
    }
    else
    {
        // Fallback to GMT+7
        UlTimeZoneInfo.Bias = -420;
    }

    if (!UlGetTimeZoneId(CurrentBootTime, &UlTimeZoneId, &NewTimeZoneBias))
    {
        return FALSE;
    }

    UlTimeZoneBias = NewTimeZoneBias;
    UlLastTimeZoneBias = (ULONG)UlTimeZoneInfo.Bias;

    if (KiUserSharedData != NULL)
    {
        KsWriteSystemTime((PKSYSTEM_TIME)&KiUserSharedData->TimeZoneBias,
                          (ULONGLONG)UlTimeZoneBias.QuadPart);
        KiUserSharedData->TimeZoneId = UlTimeZoneId;
    }

    if (HadValidBias && !UlRealTimeIsUniversal)
    {
        LONGLONG BiasDelta = NewTimeZoneBias.QuadPart - OldTimeZoneBias.QuadPart;
        if (BiasDelta != 0)
        {
            LARGE_INTEGER CurrentTime;
            KsBootTime.QuadPart += BiasDelta;
            CurrentTime.QuadPart = (LONGLONG)KsQuerySystemTime() + BiasDelta;
            KsWriteSystemTime((PKSYSTEM_TIME)&KiUserSharedData->SystemTime,
                              (ULONGLONG)CurrentTime.QuadPart);
        }
    }

    return TRUE;
}

VEASTATUS
VEAPI
VeaQuerySystemTime(
    OUT PLARGE_INTEGER SystemTime
)
{
    LARGE_INTEGER CurrentTime;
    KPROCESSOR_MODE PreviousMode;

    if (SystemTime == NULL)
    {
        return STATUS_INVALID_PARAMETER_1;
    }

    CurrentTime.QuadPart = (LONGLONG)KsQuerySystemTime();
    PreviousMode = KeGetPreviousMode();

    if (PreviousMode != KernelMode)
    {
        _VEA_TRY
        {
            ProbeForWrite((PVOID)SystemTime, sizeof(LARGE_INTEGER), sizeof(ULONG));
            *SystemTime = CurrentTime;
        }
        _VEA_EXCEPT(VEA_EXCEPTION_EXECUTE_HANDLER)
        {
            _VEA_YIELD(return STATUS_ACCESS_VIOLATION);
        }
        _VEA_END
    }
    else
    {
        *SystemTime = CurrentTime;
    }

    return STATUS_SUCCESS;
}

/* EOF */