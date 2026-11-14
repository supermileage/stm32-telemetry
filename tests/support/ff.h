#ifndef TEST_FF_H
#define TEST_FF_H

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned UINT;
typedef unsigned char BYTE;
typedef struct { unsigned open; unsigned id; } FIL;
typedef enum {
    FR_OK = 0,
    FR_DISK_ERR = 1,
    FR_INT_ERR = 2,
    FR_NO_FILE = 4,
    FR_NO_PATH = 5,
    FR_INVALID_NAME = 6,
    FR_DENIED = 7,
    FR_EXIST = 8,
    FR_INVALID_OBJECT = 9,
    FR_INVALID_PARAMETER = 19
} FRESULT;

#define FA_WRITE 2U
#define FA_CREATE_NEW 4U

FRESULT f_open(FIL *file, const char *path, BYTE mode);
FRESULT f_write(FIL *file, const void *data, UINT length, UINT *written);
FRESULT f_sync(FIL *file);
FRESULT f_close(FIL *file);
FRESULT f_mkdir(const char *path);

#ifdef __cplusplus
}
#endif

#endif
