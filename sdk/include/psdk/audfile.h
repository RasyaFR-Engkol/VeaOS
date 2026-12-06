#pragma pack(push, 1)

typedef struct _RIFF_HEADER {
    UCHAR   ChunkId[4];     /* "RIFF" */
    ULONG   ChunkSize;
    UCHAR   Format[4];      /* "WAVE" */
} RIFF_HEADER, *PRIFF_HEADER;

typedef struct _WAV_CHUNK_HEADER {
    UCHAR   Id[4];          /* "fmt ", "data", "LIST", dll. */
    ULONG   Size;
} WAV_CHUNK_HEADER, *PWAV_CHUNK_HEADER;

typedef struct _WAV_FMT_CHUNK {
    USHORT  AudioFormat;    /* 1 = PCM */
    USHORT  NumChannels;    /* 1 = Mono, 2 = Stereo */
    ULONG   SampleRate;     /* 8000..192000 */
    ULONG   ByteRate;       /* SampleRate * NumChannels * BitsPerSample / 8 */
    USHORT  BlockAlign;     /* NumChannels * BitsPerSample / 8 */
    USHORT  BitsPerSample;  /* 8, 16, 24, 32 */
} WAV_FMT_CHUNK, *PWAV_FMT_CHUNK;

#pragma pack(pop)

#define WAV_FORMAT_PCM      1