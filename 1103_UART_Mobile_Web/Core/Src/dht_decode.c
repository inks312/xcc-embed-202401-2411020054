#include "dht.h"

/* Width is the duration of the level that just ended. Ignore the host release. */
void Dht_Edge(volatile DhtFrame *f, bool high, unsigned us)
{
    switch (f->phase) {
    case RESPONSE_START:
        if (!high) f->phase = RESPONSE_LOW;
        return;
    case RESPONSE_LOW:
        if (high && us >= 55 && us <= 110) { f->phase = RESPONSE_HIGH; return; }
        break;
    case RESPONSE_HIGH:
        if (!high && us >= 55 && us <= 110) { f->phase = BIT_LOW; return; }
        break;
    case BIT_LOW:
        if (high && us >= 30 && us <= 75) { f->phase = BIT_HIGH; return; }
        break;
    case BIT_HIGH:
        if (!high && ((us >= 12 && us <= 45) || (us >= 53 && us <= 95))) {
            unsigned i = f->bits / 8;
            f->bytes[i] = (uint8_t)((f->bytes[i] << 1) | (us >= 53));
            f->phase = ++f->bits == 40 ? FRAME_DONE : BIT_LOW;
            return;
        }
        break;
    default: return;
    }
    f->phase = FRAME_BAD;
}

void Dht_Decode(Climate *sample, const uint8_t b[5])
{
    if ((uint8_t)(b[0] + b[1] + b[2] + b[3]) != b[4]) {
        sample->status = DHT_CHECKSUM;
        return;
    }
    int value = 10 * b[2] + (b[3] & 0x7F);
    sample->temperature10 = (b[3] & 0x80) ? -value : value;
    sample->humidity10 = 10U * b[0] + b[1];
    sample->valid = true;
    sample->status = DHT_OK;
}
