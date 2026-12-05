/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : codec.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : PURPOSE
 ----- Effective since 12-2026 til FOREVER ------------------------------- */

#include "redhat.h"

/* Revision History ------------------------------------------------------
 * DATE       : 03-12-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file codec.c
 * --------------------------------------------------------------------- */

VEASTATUS
VEAPI
rht_SendBusIoctl(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN ULONG IoControlCode,
    IN PVOID InputBuffer OPTIONAL,
    IN ULONG InputLength,
    OUT PVOID OutputBuffer OPTIONAL,
    IN ULONG OutputLength,
    OUT PULONG Information OPTIONAL
)
{
    POIP Oip;
    POIP_STACK NextStack;
    POBJECT_HEADER Header;
    PVOID SysBuf = NULL;
    ULONG MaxLen;
    VEASTATUS Status;

    if (!DevExt || !DevExt->LowerDeviceObject) {
        return STATUS_DEVICE_NOT_READY;
    }

    Header = OBJECT_TO_OBJECT_HEADER(DevExt->LowerDeviceObject);
    Oip = ObioAllocateOip((UCHAR)(Header->StackDepth + 1));
    if (!Oip) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    MaxLen = (InputLength > OutputLength) ? InputLength : OutputLength;
    if (MaxLen > 0) {
        SysBuf = UlAllocatePoolWithTag(NonPagedPool, MaxLen, RHT_TAG);
        if (!SysBuf) {
            UlFreePoolWithTag(Oip, OB_OIP_TAG);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        RtlZeroMemory(SysBuf, MaxLen);
        if (InputBuffer && InputLength > 0) {
            RtlCopyMemory(SysBuf, InputBuffer, InputLength);
        }
    }

    Oip->AssociatedOip.SystemBuffer = SysBuf;

    NextStack = ObioGetNextOipStackLocation(Oip);
    NextStack->MajorFunction = OIP_MJ_INTERNAL_DEVICE_CTL;
    NextStack->Parameters.DeviceControl.IoControlCode = IoControlCode;
    NextStack->Parameters.DeviceControl.InputBufferLength = InputLength;
    NextStack->Parameters.DeviceControl.OutputBufferLength = OutputLength;

    Status = ObioGoInterruptObject(DevExt->LowerDeviceObject, Oip);
    if (VEA_SUCCESS(Status)) {
        Status = Oip->StatusInformation.Status;
    }

    if (VEA_SUCCESS(Status) && OutputBuffer && OutputLength > 0 && SysBuf) {
        ULONG CopyLen = Oip->StatusInformation.Information;
        if (CopyLen > OutputLength) CopyLen = OutputLength;
        RtlCopyMemory(OutputBuffer, SysBuf, CopyLen);
    }

    if (Information) {
        *Information = Oip->StatusInformation.Information;
    }

    if (SysBuf) {
        UlFreePoolWithTag(SysBuf, RHT_TAG);
    }
    UlFreePoolWithTag(Oip, OB_OIP_TAG);
    return Status;
}

ULONG
VEAPI
rht_SendCommand(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN ULONG Command
)
{
    HDA_VERB_TRANSACTION Tx;
    VEASTATUS Status;

    Tx.Command = Command;
    Tx.Response = 0xFFFFFFFF;

    Status = rht_SendBusIoctl(
        DevExt,
        IOCTL_HDA_SEND_VERB,
        &Tx,
        sizeof(Tx),
        &Tx,
        sizeof(Tx),
        NULL
    );

    return VEA_SUCCESS(Status) ? Tx.Response : 0xFFFFFFFF;
}

ULONG
VEAPI
rht_SendVerb(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Cad,
    IN UCHAR Nid,
    IN ULONG Verb12,
    IN ULONG Parameter
)
{
    return rht_SendCommand(DevExt, COMMAND_HDA_MAKE12(Cad, Nid, Verb12, Parameter));
}

static
PHDA_WIDGET
rht_GetWidget(
    IN PRHT_DEVICE_EXTENSION DevExt, IN UCHAR Nid
)
{
    if ((ULONG)Nid < DevExt->WidgetStart ||
        (ULONG)Nid >= (ULONG)DevExt->WidgetStart + DevExt->WidgetCount) {
        return NULL;
    }
    return &DevExt->Widgets[Nid - DevExt->WidgetStart];
}

static
ULONG
rht_GetConnList(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Nid,
    OUT PUCHAR List,
    IN ULONG MaxCount
)
{
    UCHAR Cad = DevExt->CodecAddress;
    ULONG LenResp, Len, LongForm, Per, i, k, Entry, Range;
    ULONG Resp = 0, Count = 0;
    UCHAR Prev = 0;

    LenResp = rht_SendVerb(DevExt, Cad, Nid, COMMAND_HDA_VERB_GET_PARAMETER,
                          COMMAND_HDA_PARAM_CONN_LIST_LEN);
    if (LenResp == 0xFFFFFFFF) return 0;

    Len      = LenResp & 0x7F;
    LongForm = (LenResp >> 7) & 1;
    Per      = LongForm ? 2 : 4;

    for (i = 0; i < Len; i++)
    {
        if ((i % Per) == 0) {
            Resp = rht_SendVerb(DevExt, Cad, Nid, COMMAND_HDA_VERB_GET_CONN_LIST, i);
        }

        if (LongForm) {
            Entry = (Resp >> ((i % 2) * 16)) & 0xFFFF;
            Range = Entry & 0x8000;
            Entry &= 0x7FFF;
        } else {
            Entry = (Resp >> ((i % 4) * 8)) & 0xFF;
            Range = Entry & 0x80;
            Entry &= 0x7F;
        }

        if (Range && Count > 0) {
            for (k = (ULONG)Prev + 1; k <= Entry && Count < MaxCount; k++) {
                List[Count++] = (UCHAR)k;
            }
        } else if (Count < MaxCount) {
            List[Count++] = (UCHAR)Entry;
        }
        Prev = (UCHAR)Entry;
    }
    return Count;
}

VEASTATUS
VEAPI
rht_EnumerateWidgets(IN PRHT_DEVICE_EXTENSION DevExt)
{
    UCHAR Cad = DevExt->CodecAddress;
    ULONG Resp, i;
    UCHAR Start, Count;
    PHDA_WIDGET W;

    Resp = rht_SendVerb(DevExt, Cad, DevExt->AfgNid,
                       COMMAND_HDA_VERB_GET_PARAMETER,
                       COMMAND_HDA_PARAM_SUB_NODE_COUNT);
    if (Resp == 0xFFFFFFFF) return STATUS_UNSUCCESSFUL;

    Start = (UCHAR)((Resp >> 16) & 0xFF);
    Count = (UCHAR)(Resp & 0xFF);
    if (Count > HDA_MAX_WIDGETS) Count = HDA_MAX_WIDGETS;

    DevExt->WidgetStart = Start;
    DevExt->WidgetCount = Count;

    for (i = 0; i < Count; i++)
    {
        W = &DevExt->Widgets[i];
        RtlZeroMemory(W, sizeof(HDA_WIDGET));

        W->Nid  = (UCHAR)(Start + i);
        W->Caps = rht_SendVerb(DevExt, Cad, W->Nid,
                              COMMAND_HDA_VERB_GET_PARAMETER,
                              COMMAND_HDA_PARAM_WIDGET_CAPS);
        W->Type = (UCHAR)((W->Caps >> 20) & 0x0F);

        if (W->Type == HDA_WTYPE_PIN) {
            W->PinCaps   = rht_SendVerb(DevExt, Cad, W->Nid,
                                       COMMAND_HDA_VERB_GET_PARAMETER,
                                       COMMAND_HDA_PARAM_PIN_CAPS);
            W->PinConfig = rht_SendVerb(DevExt, Cad, W->Nid,
                                       COMMAND_HDA_VERB_GET_CONFIG_DEFAULT, 0);
        }

        if (W->Caps & HDA_WCAP_CONN_LIST) {
            W->ConnCount = (UCHAR)rht_GetConnList(DevExt, W->Nid, W->Conn, HDA_MAX_CONN);
        }

        DPRINT("HDA-REDHAT: NID 0x%02X type=%u caps=%08X pincaps=%08X pincfg=%08X conns=%u\n",
               W->Nid, W->Type, W->Caps, W->PinCaps, W->PinConfig, W->ConnCount);
    }
    return STATUS_SUCCESS;
}

static
BOOLEAN
rht_SearchPath(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Nid,
    IN ULONG Depth,
    OUT PUCHAR Path,
    OUT PUCHAR Sel,
    OUT PULONG PathLen
)
{
    PHDA_WIDGET W = rht_GetWidget(DevExt, Nid);
    ULONG i;

    if (!W || Depth >= HDA_MAX_PATH) return FALSE;
    if (Depth > 0 && W->Type == HDA_WTYPE_PIN) return FALSE;

    Path[Depth] = Nid;

    if (W->Type == HDA_WTYPE_AUDIO_OUT) {
        *PathLen = Depth + 1;
        return TRUE;
    }

    for (i = 0; i < W->ConnCount; i++) {
        if (rht_SearchPath(DevExt, W->Conn[i], Depth + 1, Path, Sel, PathLen)) {
            Sel[Depth] = (UCHAR)i;
            return TRUE;
        }
    }
    return FALSE;
}

VEASTATUS
VEAPI
rht_FindOutputPath(IN PRHT_DEVICE_EXTENSION DevExt)
{
    ULONG Pass, i, Conn, DefDev;
    PHDA_WIDGET W;

    for (Pass = 0; Pass < 2; Pass++)
    {
        for (i = 0; i < DevExt->WidgetCount; i++)
        {
            W = &DevExt->Widgets[i];
            if (W->Type != HDA_WTYPE_PIN) continue;
            if (!(W->PinCaps & HDA_PINCAP_OUTPUT)) continue;

            Conn = (W->PinConfig >> 30) & 0x3;
            if (Conn == 1) continue;

            DefDev = (W->PinConfig >> 20) & 0x0F;
            if (Pass == 0 && DefDev > 2) continue;

            if (rht_SearchPath(DevExt, W->Nid, 0, DevExt->OutPath,
                              DevExt->OutPathSel, &DevExt->OutPathLen))
            {
                DevExt->PinWidgetNID   = W->Nid;
                DevExt->AudioOutputNID = DevExt->OutPath[DevExt->OutPathLen - 1];

                DPRINT("HDA-REDHAT: Output path pin 0x%02X -> DAC 0x%02X (%u nodes)\n",
                       DevExt->PinWidgetNID, DevExt->AudioOutputNID, DevExt->OutPathLen);
                return STATUS_SUCCESS;
            }
        }
    }

    DPRINT("HDA-REDHAT: No output path found!\n");
    return STATUS_UNSUCCESSFUL;
}

static
ULONG
rht_GetAmpOffset(IN PRHT_DEVICE_EXTENSION DevExt, IN PHDA_WIDGET W, IN BOOLEAN Output)
{
    UCHAR Nid = (W->Caps & HDA_WCAP_AMP_OVERRIDE) ? W->Nid : DevExt->AfgNid;
    ULONG Caps = rht_SendVerb(DevExt, DevExt->CodecAddress, Nid,
                             COMMAND_HDA_VERB_GET_PARAMETER,
                             Output ? COMMAND_HDA_PARAM_OUTPUT_AMP_CAPS
                                    : COMMAND_HDA_PARAM_INPUT_AMP_CAPS);
    if (Caps == 0xFFFFFFFF) return 0;
    return Caps & 0x7F;
}

VEASTATUS
VEAPI
rht_SetupOutputPath(IN PRHT_DEVICE_EXTENSION DevExt)
{
    UCHAR Cad = DevExt->CodecAddress;
    ULONG d, Last, Offset, PinCtl, DefDev;
    PHDA_WIDGET W;

    if (DevExt->OutPathLen == 0) return STATUS_UNSUCCESSFUL;
    Last = DevExt->OutPathLen - 1;

    for (d = 0; d <= Last; d++)
    {
        W = rht_GetWidget(DevExt, DevExt->OutPath[d]);
        if (!W) continue;

        if (W->Caps & HDA_WCAP_POWER_CTRL) {
            rht_SendVerb(DevExt, Cad, W->Nid, COMMAND_HDA_VERB_SET_POWER_STATE, 0x00);
        }

        if (d < Last)
        {
            if (W->Type != HDA_WTYPE_MIXER && W->ConnCount > 1) {
                rht_SendVerb(DevExt, Cad, W->Nid, COMMAND_HDA_VERB_SET_CONN_SELECT,
                            DevExt->OutPathSel[d]);
            }

            if (W->Caps & HDA_WCAP_IN_AMP) {
                Offset = rht_GetAmpOffset(DevExt, W, FALSE);
                rht_SendCommand(DevExt, COMMAND_HDA_SET_AMP_GAIN(Cad, W->Nid,
                    COMMAND_HDA_AMP_SET_INPUT | COMMAND_HDA_AMP_SET_LEFT |
                    COMMAND_HDA_AMP_SET_RIGHT |
                    COMMAND_HDA_AMP_INDEX(DevExt->OutPathSel[d]) |
                    COMMAND_HDA_AMP_GAIN(Offset)));
            }
        }

        if (W->Caps & HDA_WCAP_OUT_AMP) {
            Offset = rht_GetAmpOffset(DevExt, W, TRUE);
            rht_SendCommand(DevExt, COMMAND_HDA_SET_AMP_GAIN(Cad, W->Nid,
                COMMAND_HDA_AMP_SET_OUTPUT | COMMAND_HDA_AMP_SET_LEFT |
                COMMAND_HDA_AMP_SET_RIGHT | COMMAND_HDA_AMP_INDEX(0) |
                COMMAND_HDA_AMP_GAIN(Offset)));
        }

        if (W->Type == HDA_WTYPE_PIN)
        {
            DefDev = (W->PinConfig >> 20) & 0x0F;
            PinCtl = HDA_PINCTL_OUT_EN;
            if (DefDev == 2 && (W->PinCaps & HDA_PINCAP_HP_DRIVE)) {
                PinCtl |= HDA_PINCTL_HP_EN;
            }
            rht_SendVerb(DevExt, Cad, W->Nid, COMMAND_HDA_VERB_SET_PIN_CTRL, PinCtl);

            if (W->PinCaps & HDA_PINCAP_EAPD) {
                rht_SendVerb(DevExt, Cad, W->Nid, COMMAND_HDA_VERB_SET_EAPD, 0x02);
            }
        }
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
rht_SetOutputVolume(
    IN PRHT_DEVICE_EXTENSION DevExt,
    IN UCHAR Left,
    IN UCHAR Right,
    IN BOOLEAN Mute
)
{
    UCHAR Cad;
    ULONG d, Caps, Offset, NumSteps, MuteCap;
    ULONG GainL, GainR, FlagsL, FlagsR;
    UCHAR CapNid;
    BOOLEAN AppliedGain = FALSE;
    PHDA_WIDGET W;

    if (!DevExt || DevExt->OutPathLen == 0) {
        return STATUS_INVALID_PARAMETER;
    }

    if (Left > 100)  Left = 100;
    if (Right > 100) Right = 100;

    Cad = DevExt->CodecAddress;

    for (d = DevExt->OutPathLen; d > 0; d--)
    {
        W = rht_GetWidget(DevExt, DevExt->OutPath[d - 1]);
        if (!W || !(W->Caps & HDA_WCAP_OUT_AMP)) {
            continue;
        }

        CapNid   = (W->Caps & HDA_WCAP_AMP_OVERRIDE) ? W->Nid : DevExt->AfgNid;
        Caps     = rht_SendVerb(DevExt, Cad, CapNid,
                               COMMAND_HDA_VERB_GET_PARAMETER,
                               COMMAND_HDA_PARAM_OUTPUT_AMP_CAPS);
        if (Caps == 0xFFFFFFFF) {
            continue;
        }

        Offset   = Caps & 0x7F;
        NumSteps = (Caps >> 8) & 0x7F;
        MuteCap  = (Caps >> 31) & 1;

        if (!AppliedGain && NumSteps > 0) {
            GainL = ((ULONG)Left  * NumSteps + 50) / 100;
            GainR = ((ULONG)Right * NumSteps + 50) / 100;
            AppliedGain = TRUE;
        } else {
            GainL = Offset;
            GainR = Offset;
        }

        FlagsL = COMMAND_HDA_AMP_SET_OUTPUT | COMMAND_HDA_AMP_SET_LEFT |
                 COMMAND_HDA_AMP_INDEX(0) | COMMAND_HDA_AMP_GAIN(GainL);
        FlagsR = COMMAND_HDA_AMP_SET_OUTPUT | COMMAND_HDA_AMP_SET_RIGHT |
                 COMMAND_HDA_AMP_INDEX(0) | COMMAND_HDA_AMP_GAIN(GainR);

        if (Mute && MuteCap) {
            FlagsL |= COMMAND_HDA_AMP_MUTE;
            FlagsR |= COMMAND_HDA_AMP_MUTE;
        }

        rht_SendCommand(DevExt, COMMAND_HDA_SET_AMP_GAIN(Cad, W->Nid, FlagsL));
        rht_SendCommand(DevExt, COMMAND_HDA_SET_AMP_GAIN(Cad, W->Nid, FlagsR));
    }

    DevExt->VolumeLeft  = Left;
    DevExt->VolumeRight = Right;
    DevExt->IsMuted     = Mute;

    return STATUS_SUCCESS;
}

/* EOF */