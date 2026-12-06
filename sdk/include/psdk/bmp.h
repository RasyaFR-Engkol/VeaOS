#pragma once

#define IMAGE_BITMAP        0
#define IMAGE_ICON          1
#define IMAGE_CURSOR        2

#pragma pack(push, 1)
typedef struct _VEA_BMP_FILE_HEADER {
    USHORT bfType;          /* 0x4D42 ('BM') */
    ULONG  bfSize;
    USHORT bfReserved1;
    USHORT bfReserved2;
    ULONG  bfOffBits;
} VEA_BMP_FILE_HEADER, *PVEA_BMP_FILE_HEADER;

typedef struct _VEA_BMP_INFO_HEADER {
    ULONG  biSize;
    LONG   biWidth;
    LONG   biHeight;
    USHORT biPlanes;
    USHORT biBitCount;
    ULONG  biCompression;
    ULONG  biSizeImage;
    LONG   biXPelsPerMeter;
    LONG   biYPelsPerMeter;
    ULONG  biClrUsed;
    ULONG  biClrImportant;
} VEA_BMP_INFO_HEADER, *PVEA_BMP_INFO_HEADER;
#pragma pack(pop)