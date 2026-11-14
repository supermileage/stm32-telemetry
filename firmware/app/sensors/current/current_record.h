#ifndef CURRENT_RECORD_H
#define CURRENT_RECORD_H

#include <stdint.h>

/** A successful current measurement, normalized before entering the logger. */
typedef struct {
    /** Signed microamps: 1000000 means 1 A. Negative current is preserved. */
    int32_t current_ua;
} current_measurement_t;

#endif
