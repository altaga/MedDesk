#ifndef MEDDESK_MEASUREMENT_H
#define MEDDESK_MEASUREMENT_H

/*
 * Common measurement contract shared by every MedDesk service.
 * Changing this file is an architectural change: record it in docs/decisions/.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Signals acquired in the prototype scope. */
typedef enum md_signal {
    MD_SIGNAL_ECG_WAVEFORM = 1,
    MD_SIGNAL_HEART_RATE = 2,
    MD_SIGNAL_SPO2 = 3,
    MD_SIGNAL_NIBP_SYSTOLIC = 4,
    MD_SIGNAL_NIBP_DIASTOLIC = 5,
    MD_SIGNAL_ACCEL_X = 6,          /* g; movement, not a vital sign */
    MD_SIGNAL_ACCEL_Y = 7,
    MD_SIGNAL_ACCEL_Z = 8
} md_signal_t;

/* Signal quality reported by the adapter that produced the sample. */
typedef enum md_quality {
    MD_QUALITY_GOOD = 0,
    MD_QUALITY_DEGRADED = 1,
    MD_QUALITY_UNAVAILABLE = 2
} md_quality_t;

/* One normalized sample. Timestamp is taken when the gateway receives the data. */
typedef struct md_measurement {
    uint64_t timestamp_ns;  /* monotonic clock, nanoseconds */
    uint32_t device_id;     /* logical device, from config/devices.example.yaml */
    md_signal_t signal;
    double value;           /* engineering units, see docs/architecture.md */
    md_quality_t quality;
} md_measurement_t;

#ifdef __cplusplus
}
#endif

#endif /* MEDDESK_MEASUREMENT_H */
