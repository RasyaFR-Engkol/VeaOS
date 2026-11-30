/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : cmos.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : CMOS Utility
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <hct.h>

/* Revision History ------------------------------------------------------
 * DATE       : 30-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file cmos.c
 * --------------------------------------------------------------------- */

/* PRIVATE ****************************************************************/

static UCHAR
HctpReadCmos(
    IN UCHAR Reg
)
{
    UCHAR Value;

    /* Mask NMI (bit 7) selama membaca agar tidak terjadi bus contention */
    __Out8(CMOS_ADDR_PORT, (Reg & 0x7F) | CMOS_NMI_DISABLE);
    Value = __In8(CMOS_DATA_PORT);

    /* Kembalikan ke register aman & buka kembali NMI */
    __Out8(CMOS_ADDR_PORT, RTC_REG_STATUS_D);
    return Value;
}

static VOID
HctpWriteCmos(
    IN UCHAR Reg,
    IN UCHAR Value
)
{
    __Out8(CMOS_ADDR_PORT, (Reg & 0x7F) | CMOS_NMI_DISABLE);
    __Out8(CMOS_DATA_PORT, Value);

    __Out8(CMOS_ADDR_PORT, RTC_REG_STATUS_D);
}

static VOID
HctpWaitForCmosReady(VOID)
{
    /* Tunggu hingga siklus update internal 1-detik chip RTC selesai */
    while (HctpReadCmos(RTC_REG_STATUS_A) & RTC_REG_A_UIP)
    {
        __YieldProcessor();
    }
}

/* PUBLIC *****************************************************************/

BOOLEAN
VEAPI
HctQueryRealTimeClock(
    OUT PTIME_FIELDS TimeFields
)
{
    ULONG_PTR Flags;
    UCHAR RegB, Sec, Min, Hour, Weekday, Day, Month, Year, Century;
    BOOLEAN IsPm;

    if (TimeFields == NULL)
    {
        return FALSE;
    }

    /* Matikan interrupt agar pembacaan tidak terpotong di tengah jendela UIP */
    Flags = __ReadEFlags();
    __Stop();

    HctpWaitForCmosReady();

    Sec     = HctpReadCmos(RTC_REG_SECONDS);
    Min     = HctpReadCmos(RTC_REG_MINUTES);
    Hour    = HctpReadCmos(RTC_REG_HOURS);
    Weekday = HctpReadCmos(RTC_REG_DAY_OF_WEEK);
    Day     = HctpReadCmos(RTC_REG_DAY_OF_MONTH);
    Month   = HctpReadCmos(RTC_REG_MONTH);
    Year    = HctpReadCmos(RTC_REG_YEAR);
    Century = HctpReadCmos(RTC_REG_CENTURY);
    RegB    = HctpReadCmos(RTC_REG_STATUS_B);

    __WriteEFlags(Flags);

    IsPm = (Hour & 0x80) != 0;
    Hour &= 0x7F;

    /* Konversi BCD -> Binary jika chip memakai mode BCD (default PC/QEMU) */
    if (!(RegB & RTC_REG_B_BINARY))
    {
        Sec     = BCD_TO_BIN(Sec);
        Min     = BCD_TO_BIN(Min);
        Hour    = BCD_TO_BIN(Hour);
        Weekday = BCD_TO_BIN(Weekday);
        Day     = BCD_TO_BIN(Day);
        Month   = BCD_TO_BIN(Month);
        Year    = BCD_TO_BIN(Year);
        if (Century != 0)
        {
            Century = BCD_TO_BIN(Century);
        }
    }

    /* Konversi format 12-jam (1..12 + bit PM) -> 24-jam (0..23) */
    if (!(RegB & RTC_REG_B_24HR))
    {
        Hour = (UCHAR)((Hour % 12) + (IsPm ? 12 : 0));
    }

    TimeFields->Year         = (Century >= 19 && Century <= 21)
                               ? (SHORT)(Century * 100 + Year)
                               : (SHORT)((Year >= 70) ? (1900 + Year) : (2000 + Year));
    TimeFields->Month        = (SHORT)Month;
    TimeFields->Day          = (SHORT)Day;
    TimeFields->Hour         = (SHORT)Hour;
    TimeFields->Minute       = (SHORT)Min;
    TimeFields->Second       = (SHORT)Sec;
    TimeFields->Milliseconds = 0;
    TimeFields->Weekday      = (Weekday >= 1 && Weekday <= 7) ? (SHORT)(Weekday - 1) : 0;

    return TRUE;
}

BOOLEAN
VEAPI
HctSetRealTimeClock(
    IN PTIME_FIELDS TimeFields
)
{
    ULONG_PTR Flags;
    UCHAR RegB, Sec, Min, Hour, Weekday, Day, Month, Year, Century;
    BOOLEAN IsPm = FALSE;

    if (TimeFields == NULL || TimeFields->Year < 1980 || TimeFields->Year > 2099)
    {
        return FALSE;
    }

    Sec     = (UCHAR)TimeFields->Second;
    Min     = (UCHAR)TimeFields->Minute;
    Hour    = (UCHAR)TimeFields->Hour;
    Day     = (UCHAR)TimeFields->Day;
    Month   = (UCHAR)TimeFields->Month;
    Year    = (UCHAR)(TimeFields->Year % 100);
    Century = (UCHAR)(TimeFields->Year / 100);
    Weekday = (UCHAR)(TimeFields->Weekday + 1); /* TIME_FIELDS: 0..6 -> CMOS: 1..7 */

    Flags = __ReadEFlags();
    __Stop();

    RegB = HctpReadCmos(RTC_REG_STATUS_B);

    /* Bekukan update clock internal selama seluruh register ditulis */
    HctpWriteCmos(RTC_REG_STATUS_B, RegB | RTC_REG_B_SET);

    /* Sesuaikan format 12-jam jika BIOS/QEMU mengonfigurasi RTC ke mode 12-jam */
    if (!(RegB & RTC_REG_B_24HR))
    {
        IsPm = (Hour >= 12);
        Hour = Hour % 12;
        if (Hour == 0)
        {
            Hour = 12;
        }
    }

    /* Konversi Binary -> BCD jika chip RTC memakai mode BCD */
    if (!(RegB & RTC_REG_B_BINARY))
    {
        Sec     = BIN_TO_BCD(Sec);
        Min     = BIN_TO_BCD(Min);
        Hour    = BIN_TO_BCD(Hour);
        Weekday = BIN_TO_BCD(Weekday);
        Day     = BIN_TO_BCD(Day);
        Month   = BIN_TO_BCD(Month);
        Year    = BIN_TO_BCD(Year);
        Century = BIN_TO_BCD(Century);
    }

    if (!(RegB & RTC_REG_B_24HR) && IsPm)
    {
        Hour |= 0x80;
    }

    HctpWriteCmos(RTC_REG_SECONDS,      Sec);
    HctpWriteCmos(RTC_REG_MINUTES,      Min);
    HctpWriteCmos(RTC_REG_HOURS,        Hour);
    HctpWriteCmos(RTC_REG_DAY_OF_WEEK,  Weekday);
    HctpWriteCmos(RTC_REG_DAY_OF_MONTH, Day);
    HctpWriteCmos(RTC_REG_MONTH,        Month);
    HctpWriteCmos(RTC_REG_YEAR,         Year);
    HctpWriteCmos(RTC_REG_CENTURY,      Century);

    /* Jalankan kembali clock RTC */
    HctpWriteCmos(RTC_REG_STATUS_B, RegB & ~RTC_REG_B_SET);

    __WriteEFlags(Flags);
    return TRUE;
}

/* EOF */