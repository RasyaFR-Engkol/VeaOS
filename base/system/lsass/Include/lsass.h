#pragma once

#include <procbind.h>
#include <winuser.h>
#include <userapi.h>
#include <kernelapi.h>
#include <kpctypes.h>
#include <psdk/sam.h>

typedef struct _LSAP_LOGON_SESSION
{
    LIST_ENTRY Entry;               // Link ke LsapLogonSessionList
    LUID LogonId;                   // ID unik sesi (misal SYSTEM_LUID = {0x3E7, 0})
    ULONG LogonType;                // Interactive, Network, Service, System, dll.
    ULONG SessionId;                // Terminal/Session ID (0 untuk console/boot)
    ULONG ReferenceCount;           // Jumlah handle/token yang masih aktif megang sesi ini
    PVEA_SID UserSid;                   // SID user pemilik sesi (misal S-1-5-18 atau SID VeaUser)
    ANSI_STRING AccountName;        // Nama akun ("SYSTEM", "VeaUser", dll.)
    ANSI_STRING AuthorityName;      // Nama domain / nama mesin ("NT AUTHORITY", "VEAOS")
    LARGE_INTEGER LogonTime;        // Timestamp kapan sesi ini dibuat
} LSAP_LOGON_SESSION, *PLSAP_LOGON_SESSION;

//
// Well Known SID macro
//

#define SECURITY_WORLD_SID_AUTHORITY    1
#define SECURITY_NT_AUTHORITY           5

#define SECURITY_WORLD_RID              0x00000000L
#define SECURITY_LOCAL_SYSTEM_RID       0x00000012L
#define SECURITY_BUILTIN_DOMAIN_RID     0x00000020L

extern PVEA_SID LsapEveryoneSid;
extern PVEA_SID LsapLocalSystemSid;
extern PVEA_SID LsapAdministratorsSid;
extern PVEA_SID LsapUsersSid;

VEASTATUS
WINAPI
LsapInitLsa(VOID);

#define LSA_AUTH_PORT_NAME      "/LsaAuthenticationPort"
#define LSA_MAX_MESSAGE_LENGTH  (sizeof(LSA_API_MSG) + 1)

VEASTATUS
WINAPI
LsapStartAuthPort(VOID);

#define LSA_MAX_PACKAGE_NAME    64
#define LSA_MAX_AUTH_BUFFER     1024

typedef enum _LSA_API_NUMBER
{
    LsaLookupAuthenticationPackageApi = 1,
    LsaLogonUserApi                   = 2,
    LsaDeregisterLogonProcessApi      = 3
} LSA_API_NUMBER;

typedef struct _LSA_LOOKUP_PACKAGE_MSG
{
    ULONG PackageNameLength;
    CHAR PackageName[LSA_MAX_PACKAGE_NAME];
    ULONG AuthenticationPackage; 
} LSA_LOOKUP_PACKAGE_MSG, *PLSA_LOOKUP_PACKAGE_MSG;

typedef struct _LSA_LOGON_USER_MSG
{
    ULONG AuthenticationPackage;                // [IN] PackageId dari lookup
    ULONG LogonType;                            // [IN] Interactive = 2
    ULONG AuthInfoLength;                       // [IN] Panjang struct kredensial
    UCHAR AuthInfo[LSA_MAX_AUTH_BUFFER];        // [IN] Username + Password
    HANDLE TokenHandle;                         // [OUT] Handle token milik client
    LUID LogonId;                               // [OUT] LUID sesi login baru
    VEASTATUS SubStatus;                        // [OUT] Detail error jika gagal
} LSA_LOGON_USER_MSG, *PLSA_LOGON_USER_MSG;

typedef struct _LSA_API_MSG
{
    KPC_MESSAGE_HEADER Header;
    VEASTATUS Status;
    LSA_API_NUMBER ApiNumber;
    union
    {
        LSA_LOOKUP_PACKAGE_MSG LookupPackage;
        LSA_LOGON_USER_MSG LogonUser;
    } Data;
} LSA_API_MSG, *PLSA_API_MSG;

extern LIST_ENTRY LsapAuthPackageList;
extern RTL_CRITICAL_SECTION LsapCriticalSection;

VEASTATUS
WINAPI
LsapCreateLogonSession(
    IN PLUID LogonId,
    IN ULONG LogonType,
    IN PCHAR AccountName,
    IN PCHAR AuthorityName,
    IN PVEA_SID UserSid
);

#define MSV1_0_PACKAGE_NAME             "VEATEAM_AUTHENTICATION_PACKAGE_V1_0"
#define MSV1_0_MAX_NAME_LENGTH          128
#define MSV1_0_MAX_PASSWORD_LENGTH      128

typedef enum _MSV1_0_LOGON_SUBMIT_TYPE
{
    MsV1_0InteractiveLogon = 2
} MSV1_0_LOGON_SUBMIT_TYPE;

typedef struct _MSV1_0_INTERACTIVE_LOGON
{
    MSV1_0_LOGON_SUBMIT_TYPE MessageType;
    CHAR LogonDomainName[MSV1_0_MAX_NAME_LENGTH];
    CHAR UserName[MSV1_0_MAX_NAME_LENGTH];
    CHAR Password[MSV1_0_MAX_PASSWORD_LENGTH];
} MSV1_0_INTERACTIVE_LOGON, *PMSV1_0_INTERACTIVE_LOGON;

typedef struct _LSA_TOKEN_INFORMATION_V1
{
    LARGE_INTEGER ExpirationTime;
    TOKEN_USER User;
    PTOKEN_GROUPS Groups;
    TOKEN_PRIMARY_GROUP PrimaryGroup;
    PTOKEN_PRIVILEGES Privileges;
    TOKEN_OWNER Owner;
    TOKEN_DEFAULT_DACL DefaultDacl;
    CHAR AccountName[MSV1_0_MAX_NAME_LENGTH];
    CHAR AuthorityName[MSV1_0_MAX_NAME_LENGTH];
} LSA_TOKEN_INFORMATION_V1, *PLSA_TOKEN_INFORMATION_V1;

//
// MSV1_0 Package Pointer
//

typedef VEASTATUS (VEAPI *PLSA_AP_INITIALIZE_PACKAGE)(
    IN ULONG AuthenticationPackageId,
    IN PVOID LsaDispatchTable,
    OUT PCHAR *AuthenticationPackageName
);

typedef VEASTATUS (VEAPI *PLSA_AP_LOGON_USER)(
    IN PCLIENT_ID ClientId,
    IN PVOID AuthenticationInformation,
    IN ULONG AuthenticationInformationLength,
    OUT PVOID *ProfileBuffer,
    OUT PULONG ProfileBufferLength,
    OUT PLUID LogonId,
    OUT PLSA_TOKEN_INFORMATION_V1 *TokenInformation,
    OUT PVEASTATUS SubStatus
);

//
// LSAP Auth Package
//

typedef struct _LSAP_AUTH_PACKAGE
{
    LIST_ENTRY Entry;
    ULONG PackageId;
    ANSI_STRING Name;
    HMODULE ModuleHandle;
    PLSA_AP_INITIALIZE_PACKAGE InitializePackage;
    PLSA_AP_LOGON_USER LogonUser;
} LSAP_AUTH_PACKAGE, *PLSAP_AUTH_PACKAGE;

VEASTATUS
VEAPI
SamIInitialize(VOID);

/* EOF */