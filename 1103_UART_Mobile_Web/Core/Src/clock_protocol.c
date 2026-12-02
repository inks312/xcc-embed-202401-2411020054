#include "clock_protocol.h"

/* 0xFF fails every position, 0x00 passes year, hour, minute and second.
   The sender therefore uses 0xFF as padding: it can never be mistaken for a
   real field, so a padded group can never be accepted as a date. */
bool Clock_FieldValid(uint8_t position, uint8_t value)
{
    switch (position) {
    case 0: return value <= 99;                    /* 2000..2099 */
    case 1: return value >= 1 && value <= 12;
    case 2: return value >= 1 && value <= 31;
    case 3: return value >= 1 && value <= 7;
    case 4: return value <= 23;
    case 5: return value <= 59;
    case 6: return value <= 59;
    default: return false;
    }
}

ClockResult Clock_Receive(Receiver *rx, uint8_t byte, Clock *candidate)
{
    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    rx->bytes++;
    if (!Clock_FieldValid(rx->position, byte)) {
        rx->position = 0;   /* boundary recovered without waiting for byte 7 */
        return CLOCK_WAIT;
    }
    rx->packet[rx->position++] = byte;
    if (rx->position < 7) return CLOCK_WAIT;
    rx->position = 0;
    const uint8_t *p = rx->packet;
    unsigned limit = days[p[1] - 1];
    if (p[1] == 2 && p[0] % 4 == 0) ++limit; /* Valid for 2000..2099. */
    if (p[2] > limit) return CLOCK_TIME_INVALID;
    *candidate = (Clock){p[0],p[1],p[2],p[3],p[4],p[5],p[6]};
    return CLOCK_TIME_OK;
}

void Clock_Tick(volatile Clock *clock)
{
    if (++clock->second < 60) return;
    clock->second = 0;
    if (++clock->minute < 60) return;
    clock->minute = 0;
    clock->hour = (clock->hour + 1) % 24;
}

void Clock_Adjust(volatile Clock *clock, unsigned key)
{
    if (key == 0) clock->hour = (clock->hour + 1) % 24;
    if (key == 1) clock->minute = (clock->minute + 1) % 60;
    if (key == 2) clock->second = (clock->second + 1) % 60;
}
