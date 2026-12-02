#ifndef DHT_H
#define DHT_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { DHT_WAIT, DHT_OK, DHT_TIMEOUT, DHT_TIMING, DHT_CHECKSUM } DhtStatus;
typedef struct {
    DhtStatus status;
    bool valid;
    int temperature10;
    unsigned humidity10;
} Climate;
typedef enum {
    RESPONSE_START, RESPONSE_LOW, RESPONSE_HIGH, BIT_LOW, BIT_HIGH, FRAME_DONE, FRAME_BAD
} DhtPhase;
typedef struct {
    DhtPhase phase;
    uint8_t bytes[5], bits;
} DhtFrame;
/* What the scheduler did on this call: nothing, a fresh sample, or a failure.
   A failure keeps the last valid reading and time in the Climate structure. */
typedef enum { SENSOR_IDLE, SENSOR_MEASURED, SENSOR_FAILED } SensorEvent;
void Dht_Edge(volatile DhtFrame *frame, bool high, unsigned width_us);
void Dht_Decode(Climate *sample, const uint8_t bytes[5]);
void Sensor_Init(void);
SensorEvent Sensor_Poll(Climate *sample);
#endif
