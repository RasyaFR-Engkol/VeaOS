#pragma once

#include <procbind.h>

typedef USHORT ATOM;
typedef INT    BOOL;
typedef struct _SECURITY_ATTRIBUTES
{
    DWORD nLength;
    PVOID lpSecurityDescriptor;
    BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *PSECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

#ifndef DPRINT
#define DPRINT(fmt, ...) \
    do { \
        KdPrintf("[%s:%d] ", __FILE__, __LINE__); \
        KdPrintf(fmt, ##__VA_ARGS__); \
    } while (0)

#endif