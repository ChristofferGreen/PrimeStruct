/* The declarations of zlib.h that the bindgen golden test reads, with the signatures of zlib 1.2. */
#ifndef ZLIB_SUBSET_H
#define ZLIB_SUBSET_H

#define ZLIB_VERNUM 0x12b0
#define Z_OK 0
#define Z_STREAM_END 1
#define Z_BUF_ERROR (-5)
#define Z_BEST_COMPRESSION 9
#define Z_UNUSED(x) (void)(x)

typedef unsigned char Bytef;
typedef unsigned int uInt;
typedef unsigned long uLong;
typedef unsigned long uLongf;

#ifdef __cplusplus
extern "C" {
#endif

const char *zlibVersion(void);
uLong crc32(uLong crc, const Bytef *buf, uInt len);
uLong adler32(uLong adler, const Bytef *buf, uInt len);
uLong compressBound(uLong sourceLen);
int compress(Bytef *dest, uLongf *destLen, const Bytef *source, uLong sourceLen);
int uncompress(Bytef *dest, uLongf *destLen, const Bytef *source, uLong sourceLen);

#ifdef __cplusplus
}
#endif

#endif
