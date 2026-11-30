/* VeaOS SPDX License ----------------------------------------------------
   SPDX-License-Identifier: GPL-2.0-only
   LICENSE     : GNU General Public License v2.0
   FILE        : sam.c
   CREATOR     : RasyaFR-Engkol
   MAINTAINER  : VeaOS Team
   PURPOSE     : SAM Service
 ----- Effective since 11-2026 til FOREVER ------------------------------- */

#include <lsass.h>

/* Revision History ------------------------------------------------------
 * DATE       : 29-11-2026
 * NAME       : RasyaFR-Engkol
 * REVISION   : Creating file sam.c
 * --------------------------------------------------------------------- */

/* VARIABLE ***************************************************************/

#define SAM_ROOT_PATH           "/REGISTRY/MACHINE/SAM"
#define SAM_ACCOUNT_USERS_PATH  "/REGISTRY/MACHINE/SAM/Domains/Account/Users"
#define SAM_USER_NAMES_PATH     "/REGISTRY/MACHINE/SAM/Domains/Account/Users/Names"
#define SAM_DEFAULT_MACHINE_ID  0x00000015L

#define ROTL32(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define F_MD4(x, y, z) (((x) & (y)) | ((~(x)) & (z)))
#define G_MD4(x, y, z) (((x) & (y)) | ((x) & (z)) | ((y) & (z)))
#define H_MD4(x, y, z) ((x) ^ (y) ^ (z))

static HANDLE SampRootKeyHandle = NULL;
static ULONG SampMachineDomainId = SAM_DEFAULT_MACHINE_ID;
static SAM_DOMAIN_F SampAccountDomainF;
static BOOLEAN SampDomainPolicyLoaded = FALSE;

/* PRIVATE ****************************************************************/

static
VEASTATUS
SampOpenRegistryKeyEx(
    OUT PHANDLE KeyHandle,
    IN PCSTR KeyPath,
    IN ACCESS_MASK DesiredAccess
)
{
    OBJECT_ATTRIBUTES ObjAttr;
    ANSI_STRING PathStr;

    RtlInitAnsiString(&PathStr, (PCHAR)KeyPath);
    RtlZeroMemory(&ObjAttr, sizeof(OBJECT_ATTRIBUTES));
    ObjAttr.ObjectName = &PathStr;

    return VeaOpenVeaKey(KeyHandle, DesiredAccess, &ObjAttr);
}

static
VEASTATUS
SampOpenRegistryKey(
    OUT PHANDLE KeyHandle,
    IN PCSTR KeyPath
)
{
    return SampOpenRegistryKeyEx(KeyHandle, KeyPath, KEY_READ);
}

static VOID
SampComputeNtHash(
    IN PCSTR Password,
    OUT UCHAR OutHash[16]
)
{
    UCHAR Buf[320];
    ULONG ByteLen = 0;

    RtlZeroMemory(Buf, sizeof(Buf));

    // Konversi ASCII/UTF-8 ke UTF-16LE (maks 128 karakter = 256 byte)
    if (Password != NULL)
    {
        for (ULONG i = 0; Password[i] != '\0' && ByteLen + 2 <= 256; i++)
        {
            Buf[ByteLen]     = (UCHAR)Password[i];
            Buf[ByteLen + 1] = 0x00;
            ByteLen += 2;
        }
    }

    // Padding RFC 1320 (identik dengan generator SAM.VKEY)
    ULONG NewLen = ByteLen + 1;
    while ((NewLen % 64) != 56)
    {
        NewLen++;
    }

    Buf[ByteLen] = 0x80;
    ULONGLONG BitLen = (ULONGLONG)ByteLen * 8;
    RtlCopyMemory(Buf + NewLen, &BitLen, sizeof(ULONGLONG));

    ULONG A = 0x67452301, B = 0xEFCDAB89, C = 0x98BADCFE, D = 0x10325476;
    ULONG TotalLen = NewLen + 8;

    for (ULONG Offset = 0; Offset < TotalLen; Offset += 64)
    {
        ULONG *X = (ULONG *)(Buf + Offset);
        ULONG AA = A, BB = B, CC = C, DD = D;
        ULONG *r[4] = { &A, &D, &C, &B };

        INT s1[4] = { 3, 7, 11, 19 };
        for (INT i = 0; i < 16; i++)
        {
            INT k = i % 4;
            *r[k] = ROTL32(*r[k] + F_MD4(*r[(k+1)%4], *r[(k+2)%4], *r[(k+3)%4]) + X[i], s1[k]);
        }

        INT idx2[16] = { 0,4,8,12, 1,5,9,13, 2,6,10,14, 3,7,11,15 };
        INT s2[4] = { 3, 5, 9, 13 };
        for (INT i = 0; i < 16; i++)
        {
            INT k = i % 4;
            *r[k] = ROTL32(*r[k] + G_MD4(*r[(k+1)%4], *r[(k+2)%4], *r[(k+3)%4]) + X[idx2[i]] + 0x5A827999, s2[k]);
        }

        INT idx3[16] = { 0,8,4,12, 2,10,6,14, 1,9,5,13, 3,11,7,15 };
        INT s3[4] = { 3, 9, 11, 15 };
        for (INT i = 0; i < 16; i++)
        {
            INT k = i % 4;
            *r[k] = ROTL32(*r[k] + H_MD4(*r[(k+1)%4], *r[(k+2)%4], *r[(k+3)%4]) + X[idx3[i]] + 0x6ED9EBA1, s3[k]);
        }

        A += AA; B += BB; C += CC; D += DD;
    }

    RtlCopyMemory(OutHash + 0,  &A, 4);
    RtlCopyMemory(OutHash + 4,  &B, 4);
    RtlCopyMemory(OutHash + 8,  &C, 4);
    RtlCopyMemory(OutHash + 12, &D, 4);
}

static ULONGLONG
SampGetPolicy100Ns(
    IN ULONGLONG Raw100NsValue,
    IN ULONGLONG Default100Ns
)
{
    if (!SampDomainPolicyLoaded || Raw100NsValue == 0)
    {
        return Default100Ns;
    }

    LONGLONG SignedVal = (LONGLONG)Raw100NsValue;
    return (SignedVal < 0) ? (ULONGLONG)(-SignedVal) : (ULONGLONG)SignedVal;
}

/* PUBLIC *****************************************************************/

VEASTATUS
VEAPI
SamIInitialize(VOID)
{
    VEASTATUS Status;
    HANDLE DomainKey = NULL;

    KdPrintf("[SAMSRV] Initializing SAM database server...\n");

    //
    // 1. Buka root handle /REGISTRY/MACHINE/SAM (memastikan SAM.vkey sudah di-mount)
    //
    Status = SampOpenRegistryKey(&SampRootKeyHandle, SAM_ROOT_PATH);
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[SAMSRV] Failed to open %s (Status=0x%08X)\n",
                 SAM_ROOT_PATH, Status);
        return Status;
    }

    Status = SampOpenRegistryKey(&DomainKey, SAM_ACCOUNT_DOMAIN_PATH);
    if (VEA_SUCCESS(Status))
    {
        ANSI_STRING ValNameF;
        ULONG ValType = 0;
        ULONG ResultLen = 0;

        RtlInitAnsiString(&ValNameF, "F");
        RtlZeroMemory(&SampAccountDomainF, sizeof(SampAccountDomainF));

        Status = VeaQueryValueKey(
            DomainKey,
            &ValNameF,
            &ValType,
            &SampAccountDomainF,
            sizeof(SAM_DOMAIN_F),
            &ResultLen
        );
        VeaClose(DomainKey);

        if (VEA_SUCCESS(Status) && ResultLen >= sizeof(SAM_DOMAIN_F))
        {
            SampDomainPolicyLoaded = TRUE;
            KdPrintf("[SAMSRV] Domain policy loaded (LockoutThreshold=%u)\n",
                     SampAccountDomainF.LockoutThreshold);
        }
    }

    return STATUS_SUCCESS;
}

VEASTATUS
VEAPI
SampVerifyUserCredentials(
    IN PCSTR UserName,
    IN PCSTR Password,
    OUT PVEA_SID UserSid,
    OUT PBOOLEAN IsAdmin,
    OUT PVEASTATUS SubStatus
)
{
    HANDLE UserNameKey = NULL;
    CHAR NameKeyPath[128];
    ULONG UserRid = 1000;
    VEASTATUS Status;

    if (SubStatus != NULL)
    {
        *SubStatus = STATUS_SUCCESS;
    }

    if (UserName == NULL || UserName[0] == '\0' || UserSid == NULL || IsAdmin == NULL)
    {
        DPRINT("[SAM] UserName is NULL or something is NULL\n");
        return STATUS_INVALID_PARAMETER;
    }

    //
    // 1. Cek keberadaan akun di /REGISTRY/MACHINE/SAM/Domains/Account/Users/Names/<UserName>
    //
    RtlStringCbPrintfA(NameKeyPath, sizeof(NameKeyPath), "%s/%s", SAM_USER_NAMES_PATH, UserName);

    Status = SampOpenRegistryKey(&UserNameKey, NameKeyPath);
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[SAMSRV] User '%s' not found in SAM (Status=0x%08X)\n",
                 UserName, Status);
        return STATUS_NO_SUCH_USER;
    }

    //
    // 2. Baca RID dari value RID di key Names/<UserName>
    //
    ANSI_STRING RidValName;
    ULONG ValType = 0;
    ULONG RidData = 0;
    ULONG ResultLen = 0;

    RtlInitAnsiString(&RidValName, "RID");
    Status = VeaQueryValueKey(
        UserNameKey,
        &RidValName,
        &ValType,
        &RidData,
        sizeof(ULONG),
        &ResultLen
    );
    VeaClose(UserNameKey);

    if (VEA_SUCCESS(Status) && ResultLen == sizeof(ULONG))
    {
        UserRid = RidData;
    }

    //
    // 3. Buka Users/<RID> dengan KEY_READ | KEY_SET_VALUE agar bisa update Blob F
    //
    HANDLE UserRidKey = NULL;
    CHAR UserKeyPath[128];
    RtlStringCbPrintfA(UserKeyPath, sizeof(UserKeyPath), "%s/%08X", SAM_ACCOUNT_USERS_PATH, UserRid);

    Status = SampOpenRegistryKeyEx(&UserRidKey, UserKeyPath, KEY_READ | KEY_SET_VALUE);
    if (!VEA_SUCCESS(Status))
    {
        KdPrintf("[SAMSRV] Failed to open user key %s (Status=0x%08X)\n",
                 UserKeyPath, Status);
        return Status;
    }

    // 3a. Baca Blob F (Fixed 80 bytes) -> Cek status akun & AdminCount
    ANSI_STRING ValNameF;
    SAM_USER_F UserF;
    RtlZeroMemory(&UserF, sizeof(UserF));
    RtlInitAnsiString(&ValNameF, "F");

    Status = VeaQueryValueKey(
        UserRidKey,
        &ValNameF,
        &ValType,
        &UserF,
        sizeof(SAM_USER_F),
        &ResultLen
    );
    if (!VEA_SUCCESS(Status) || ResultLen < sizeof(SAM_USER_F))
    {
        VeaClose(UserRidKey);
        KdPrintf("[SAMSRV] Failed to read Blob F for RID 0x%X (Status=0x%08X, Len=%u)\n",
                 UserRid, Status, ResultLen);
        return VEA_SUCCESS(Status) ? STATUS_INVALID_PARAMETER : Status;
    }

    if (UserF.UserAccountControl & USER_ACCOUNT_DISABLED)
    {
        VeaClose(UserRidKey);
        KdPrintf("[SAMSRV] Account '%s' (RID=0x%X) is disabled\n", UserName, UserRid);
        if (SubStatus != NULL) *SubStatus = STATUS_ACCOUNT_DISABLED;
        return STATUS_ACCOUNT_DISABLED;
    }

    LARGE_INTEGER NowTime;
    VeaQuerySystemTime(&NowTime);
    ULONGLONG Now100Ns = (ULONGLONG)NowTime.QuadPart;
    ULONGLONG LockoutDuration100Ns = SampGetPolicy100Ns(
        SampAccountDomainF.LockoutDuration,
        15ULL * 60ULL * 10000000ULL // Fallback 15 menit (satuan 100-ns)
    );

    if (UserF.UserAccountControl & USER_ACCOUNT_AUTO_LOCKED)
    {
        ULONGLONG LockedAt100Ns = (ULONGLONG)UserF.LastLogoff;

        /* Proteksi jika jam RTC sempat dimundurkan manual saat terkunci */
        if (Now100Ns < LockedAt100Ns)
        {
            UserF.LastLogoff = Now100Ns;
            VeaSetValueKey(UserRidKey, &ValNameF, 0, FILE_KEY_BINARY, &UserF, sizeof(SAM_USER_F));
            VeaFlushKey(UserRidKey);
            VeaClose(UserRidKey);
            if (SubStatus != NULL) *SubStatus = STATUS_ACCOUNT_LOCKED_OUT;
            return STATUS_ACCOUNT_LOCKED_OUT;
        }

        ULONGLONG Elapsed100Ns = Now100Ns - LockedAt100Ns;
        if (Elapsed100Ns < LockoutDuration100Ns)
        {
            ULONG RemainingSec = (ULONG)((LockoutDuration100Ns - Elapsed100Ns + 9999999ULL) / 10000000ULL);
            VeaClose(UserRidKey);
            KdPrintf("[SAMSRV] Account '%s' is locked out (%u sec remaining)\n",
                    UserName, RemainingSec);
            if (SubStatus != NULL) *SubStatus = STATUS_ACCOUNT_LOCKED_OUT;
            return STATUS_ACCOUNT_LOCKED_OUT;
        }

        /* Durasi lockout sudah habis -> auto-unlock akun */
        UserF.UserAccountControl &= ~USER_ACCOUNT_AUTO_LOCKED;
        UserF.BadPasswordCount = 0;
        KdPrintf("[SAMSRV] Account '%s' lockout expired, auto-unlocked\n", UserName);
    }

    // 3b. Baca Blob V (Variable) -> Verifikasi NT Hash
    ANSI_STRING ValNameV;
    UCHAR VBuf[768];
    RtlZeroMemory(VBuf, sizeof(VBuf));
    RtlInitAnsiString(&ValNameV, "V");

    Status = VeaQueryValueKey(
        UserRidKey,
        &ValNameV,
        &ValType,
        VBuf,
        sizeof(VBuf),
        &ResultLen
    );
    if (!VEA_SUCCESS(Status) || ResultLen < sizeof(SAM_USER_V_HEADER))
    {
        VeaClose(UserRidKey);
        KdPrintf("[SAMSRV] Failed to read Blob V for RID 0x%X (Status=0x%08X, Len=%u)\n",
                 UserRid, Status, ResultLen);
        return VEA_SUCCESS(Status) ? STATUS_INVALID_PARAMETER : Status;
    }

    PSAM_USER_V_HEADER VHeader = (PSAM_USER_V_HEADER)VBuf;
    SAM_V_ENTRY NtHashEntry = VHeader->Entries[SAM_USER_V_NT_HASH];
    BOOLEAN PasswordValid = FALSE;

    if (NtHashEntry.Length == 16)
    {
        ULONG HashEndOffset = sizeof(SAM_USER_V_HEADER) + NtHashEntry.Offset + 16;
        if (HashEndOffset > ResultLen)
        {
            VeaClose(UserRidKey);
            KdPrintf("[SAMSRV] Corrupt Blob V NT_HASH bounds for RID 0x%X\n", UserRid);
            return STATUS_INVALID_PARAMETER;
        }

        PUCHAR StoredHash = VBuf + sizeof(SAM_USER_V_HEADER) + NtHashEntry.Offset;
        UCHAR InputHash[16];
        SampComputeNtHash(Password, InputHash);

        PasswordValid = (RtlCompareMemory(StoredHash, InputHash, 16) == 16) ? TRUE : FALSE;
    }
    else if (NtHashEntry.Length == 0)
    {
        PasswordValid = (Password == NULL || Password[0] == '\0') ? TRUE : FALSE;
    }
    else
    {
        VeaClose(UserRidKey);
        return STATUS_INVALID_PARAMETER;
    }

    if (!PasswordValid)
    {
        VEASTATUS FailStatus = STATUS_WRONG_PASSWORD;
        USHORT Threshold = (SampDomainPolicyLoaded && SampAccountDomainF.LockoutThreshold > 0)
            ? SampAccountDomainF.LockoutThreshold
            : 5; // Fallback 5x percobaan

        ULONGLONG Window100Ns = SampGetPolicy100Ns(
            SampAccountDomainF.LockoutObservationWindow,
            15ULL * 60ULL * 10000000ULL
        );

        if (UserF.BadPasswordCount > 0 &&
            Now100Ns >= (ULONGLONG)UserF.LastLogoff &&
            (Now100Ns - (ULONGLONG)UserF.LastLogoff) > Window100Ns)
        {
            UserF.BadPasswordCount = 0;
        }

        UserF.BadPasswordCount++;
        UserF.LastLogoff = Now100Ns;

        if (UserF.BadPasswordCount >= Threshold)
        {
            UserF.UserAccountControl |= USER_ACCOUNT_AUTO_LOCKED;
            FailStatus = STATUS_ACCOUNT_LOCKED_OUT;
            KdPrintf("[SAMSRV] Account '%s' LOCKED OUT after %u failed attempts\n",
                     UserName, UserF.BadPasswordCount);
        }
        else
        {
            KdPrintf("[SAMSRV] Wrong password for user '%s' (Attempt %u/%u)\n",
                     UserName, UserF.BadPasswordCount, Threshold);
        }

        if (SubStatus != NULL) *SubStatus = FailStatus;

        VeaSetValueKey(UserRidKey, &ValNameF, 0, FILE_KEY_BINARY, &UserF, sizeof(SAM_USER_F));
        VeaFlushKey(UserRidKey);
        VeaClose(UserRidKey);
        return FailStatus;
    }

    // Password cocok: reset BadPasswordCount, naikkan LogonCount, lalu flush ke SAM.VKEY
    UserF.BadPasswordCount = 0;
    UserF.LogonCount++;
    VeaSetValueKey(UserRidKey, &ValNameF, 0, FILE_KEY_BINARY, &UserF, sizeof(SAM_USER_F));
    VeaFlushKey(UserRidKey);
    VeaClose(UserRidKey);

    //
    // 4. Bentuk SID user penuh: S-1-5-<MachineDomainId>-<UserRid>
    //
    Status = RtlInitializeSid(
        UserSid,
        SECURITY_NT_AUTHORITY,
        SampMachineDomainId,
        UserRid
    );
    if (!VEA_SUCCESS(Status))
    {
        return Status;
    }

    //
    // 5. Tentukan keanggotaan Administrators dari Blob F
    //
    *IsAdmin = (UserF.AdminCount != 0) ? TRUE : FALSE;

    KdPrintf("[SAMSRV] Verified user '%s' (RID=%u, Admin=%u, LogonCount=%u)\n",
             UserName, UserRid, *IsAdmin, UserF.LogonCount);

    return STATUS_SUCCESS;
}

/* EOF */