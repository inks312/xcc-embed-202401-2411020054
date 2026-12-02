#ifndef CLOCK_PROTOCOL_H
#define CLOCK_PROTOCOL_H
#include <stdbool.h>
#include <stdint.h>

/* Seven-byte date packet: year-2000, month, day, ISO weekday (Monday = 1),
   hour, minute, second. Every field is checked as it arrives so that one bad
   byte restores the group boundary immediately (self-synchronising). */
typedef struct {
    uint8_t year, month, day, weekday, hour, minute, second;
} Clock;

typedef enum {
    CLOCK_WAIT,          /* group still open, nothing to report */
    CLOCK_TIME_OK,       /* seven valid bytes, candidate filled in */
    CLOCK_TIME_INVALID   /* seven bytes passed field checks but not the calendar */
} ClockResult;

typedef struct {
    uint8_t packet[7], position;
    uint32_t bytes;      /* bytes processed since reset, reported by ACK,n */
} Receiver;

ClockResult Clock_Receive(Receiver *rx, uint8_t byte, Clock *candidate);
bool Clock_FieldValid(uint8_t position, uint8_t value);
void Clock_Tick(volatile Clock *clock);
void Clock_Adjust(volatile Clock *clock, unsigned key);
#endif
