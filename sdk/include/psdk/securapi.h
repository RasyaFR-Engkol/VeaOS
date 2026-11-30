#pragma once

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

VEASTATUS
VEAPI
LsaLogonUser(
    IN HANDLE LsaHandle,
    IN ULONG AuthenticationPackage,
    IN ULONG LogonType,
    IN PVOID AuthenticationInformation,
    IN ULONG AuthenticationInformationLength,
    OUT PHANDLE Token,
    OUT PLUID LogonId,
    OUT PVEASTATUS SubStatus
);

VEASTATUS
VEAPI
LsaConnectUntrusted(
    OUT PHANDLE LsaHandle
);

VEASTATUS
VEAPI
LsaLookupAuthenticationPackage(
    IN HANDLE LsaHandle,
    IN PCSTR PackageName,
    OUT PULONG AuthenticationPackage
);

/* EOF */