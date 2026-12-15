#pragma once

#include <procbind.h>
#include <psdk/csrheader.h>
// FIXME: make userdef.h
#include <psdk/userapi.h>
#include <psdk/processthreadsapi.h>
#include <psdk/winuser.h>
#include <psdk/userapi.h>
#include <psdk/usererror.h>
#include <psdk/kernelapi.h>
#include <psdk/kernelapi.h>
#include <vz_wrappers.h>

#define UserSharedData          ((CONST KUSER_SHARED_DATA *)MM_SHARED_USER_DATA_VA)

#define FIND_BUFFER_SIZE 4096

typedef struct _BASEP_FIND_FILE_HANDLE {
    HANDLE      DirHandle;
    ANSI_STRING Pattern;
    CHAR        PatternBuf[MAX_PATH];
    ULONG       BufferOffset;
    ULONG       BufferLength;
    BOOLEAN     HasMoreData;
    UCHAR       Buffer[FIND_BUFFER_SIZE];
} BASEP_FIND_FILE_HANDLE, *PBASEP_FIND_FILE_HANDLE;

typedef struct _VEA_GMEM_HEADER {
    ULONG  Magic;
    ULONG  Flags;
    SIZE_T Size;
    SIZE_T Reserved;
} VEA_GMEM_HEADER, *PVEA_GMEM_HEADER;

#define VEA_GMEM_MAGIC  0x4D454D47

PCHAR
BaseGetEnvValue(
    IN PCHAR EnvBlock,
    IN PCHAR VarName
);

/* EOF */