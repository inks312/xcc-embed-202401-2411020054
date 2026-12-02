#ifndef TELEMETRY_H
#define TELEMETRY_H
#include <stdbool.h>
#include <stdint.h>

/* Text line sender. Messages are formatted into a ring and drained by
   Telemetry_Flush from the main loop, so a missing USB bridge, a closed
   serial assistant or a full ring can never stall the board. */
typedef struct {
    void (*write)(uint8_t byte);   /* hand one byte to the USART data register */
    bool (*ready)(void);           /* true when the data register accepts a byte */
} TelemetryPort;

void Telemetry_Bind(const TelemetryPort *port);
void Telemetry_Flush(void);
unsigned Telemetry_Pending(void);
uint32_t Telemetry_Dropped(void);

void Telemetry_Boot(unsigned version);
void Telemetry_Env(uint32_t sequence, int temperature10, int humidity10);
void Telemetry_Error(unsigned code);
void Telemetry_Ack(uint32_t bytes);
void Telemetry_Time(bool accepted);
#endif
