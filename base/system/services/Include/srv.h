#pragma once

#include <procbind.h>
#include <userapi.h>
#include <kernelapi.h>
#include <advapi.h>
#include <veaso.h>
#include <vz_wrappers.h>

#define SCM_MAX_SERVICE_NAME    MAX_PATH

typedef enum _SCM_API_NUMBER
{
    ScmApiOpenManager = 1,
    ScmApiOpenService,
    ScmApiCloseHandle,
    ScmApiStartService,
    ScmApiControlService,
    ScmApiQueryServiceStatus,
    ScmApiRegisterDispatcher,  
    ScmApiSetServiceStatus, 
    ScmApiDispatchControl 
} SCM_API_NUMBER;

typedef struct _SERVICE_STATUS
{
    ULONG dwServiceType;     
    ULONG dwCurrentState;    
    ULONG dwControlsAccepted;     
    ULONG dwWin32ExitCode;
    ULONG dwServiceSpecificExitCode;
    ULONG dwCheckPoint;
    ULONG dwWaitHint;
} SERVICE_STATUS, *PSERVICE_STATUS;

typedef struct _SERVICE_MESSAGE
{
    KPC_MESSAGE_HEADER Header;
    SCM_API_NUMBER ApiNumber;
    VEASTATUS Status;

    union
    {
        struct
        {
            ULONG  DesiredAccess;
            CHAR   ServiceName[SCM_MAX_SERVICE_NAME];
            HANDLE OutHandle;
        } Open;

        struct
        {
            HANDLE ServiceHandle;
        } Close;

        struct
        {
            HANDLE ServiceHandle;
            ULONG  ArgCount;
        } Start;

        struct
        {
            HANDLE         ServiceHandle;
            ULONG          ControlCode;   
            SERVICE_STATUS ServiceStatus; 
        } Control;

        struct
        {
            ULONG          ProcessId;
            CHAR           ServiceName[SCM_MAX_SERVICE_NAME];
            SERVICE_STATUS ServiceStatus;
            HANDLE         ControlEvent; 
        } Worker;

        struct
        {
            ULONG ControlCode;
            ULONG EventType;
        } Dispatch;
    } Data;
} SERVICE_MESSAGE, *PSERVICE_MESSAGE;

typedef struct _SCM_SERVICE_ENTRY
{
    LIST_ENTRY     ListEntry;
    CHAR           ServiceName[SCM_MAX_SERVICE_NAME];
    CHAR           ImagePath[260];
    ULONG          ServiceType;     
    ULONG          StartType;      
    ULONG          ProcessId;
    HANDLE         ProcessHandle;
    HANDLE         ControlEvent;   
    SERVICE_STATUS Status;
} SCM_SERVICE_ENTRY, *PSCM_SERVICE_ENTRY;

/* EOF */