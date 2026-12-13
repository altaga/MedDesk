#ifndef MEDDESK_MEASUREMENT_H
#define MEDDESK_MEASUREMENT_H

/*
 * Common measurement contract shared by every MedDesk service.
 * Changing this file is an architectural change: record it in docs/decisions.md.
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
    /* 4 and 5 were blood pressure, removed by decision 0010: never reuse them, old recordings hold them. */
    MD_SIGNAL_ACCEL_X = 6,          /* g; movement, not a vital sign */
    MD_SIGNAL_ACCEL_Y = 7,
    MD_SIGNAL_ACCEL_Z = 8,
    MD_SIGNAL_PLETH_WAVEFORM = 9,   /* pulse oximeter curve, relative sensor units */
    /* Raw output of the movement model on the wearable (decision 0011): probability in percent of each
     * class, unfiltered. Movement only, never a statement about anybody's health. */
    MD_SIGNAL_MODEL_BASELINE = 10,
    MD_SIGNAL_MODEL_BICEP_CURL = 11,
    MD_SIGNAL_MODEL_ELBOW_FLEXION = 12,
    MD_SIGNAL_MODEL_LATERAL_RAISE = 13
} md_signal_t;

/* Signal quality reported by the adapter that produced the sample. */
typedef enum md_quality {
    MD_QUALITY_GOOD = 0,
    MD_QUALITY_DEGRADED = 1,
    MD_QUALITY_UNAVAILABLE = 2
} md_quality_t;

/*
 * Condition of an instrument, decided by its adapter (decision 0010). It is not a measurement and says
 * nothing about anybody's health: only whether the chain from the body to the gateway is working.
 */
typedef enum md_state {
    MD_STATE_UNKNOWN = 0,       /* no adapter has reported lately */
    MD_STATE_NO_DEVICE = 1,     /* the gateway does not hear the instrument */
    MD_STATE_NO_SENSOR = 2,     /* the instrument answers, its sensor does not */
    MD_STATE_STANDBY = 3,       /* ready, nothing to measure: no finger, no electrodes */
    MD_STATE_BAD_SIGNAL = 4,    /* something is there but cannot be read */
    MD_STATE_OK = 5,
    MD_STATE_NO_CABLE = 6       /* the instrument works, its patient cable is unplugged */
} md_state_t;

/* One normalized sample. Timestamp is taken when the gateway receives the data. */
typedef struct md_measurement {
    uint64_t timestamp_ns;  /* monotonic clock, nanoseconds */
    uint32_t device_id;     /* logical device, --device-id in services/system.example.conf */
    md_signal_t signal;
    double value;           /* engineering units, see docs/architecture.md */
    md_quality_t quality;
} md_measurement_t;

#ifdef __cplusplus
}
#endif

#endif /* MEDDESK_MEASUREMENT_H */
