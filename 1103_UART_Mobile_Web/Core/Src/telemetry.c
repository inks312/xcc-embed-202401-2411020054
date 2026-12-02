#include "telemetry.h"

#define RING_SIZE 256U
#define LINE_SIZE 48U

static uint8_t ring[RING_SIZE];
static volatile unsigned head, tail, dropped;
static TelemetryPort port;

/* ---------------------------------------------------------------------------
 * 手写格式化：原来的实现每条消息都调用一次 snprintf——每收到一个下行字节就要
 * 发一条 ACK，也就是每字节都要走一遍可变参数解析和格式串扫描，并占用 48 字节
 * 栈缓冲。这里只有"十进制无符号数"和"固定一位小数"两种需求，自己拼更快、
 * 栈占用更可控，也不需要格式串解析。
 * ------------------------------------------------------------------------ */
static unsigned append_text(char *dst, unsigned pos, const char *text)
{
    while ((*text != '\0') && (pos < LINE_SIZE)) {
        dst[pos++] = *text++;
    }
    return pos;
}

static unsigned append_uint(char *dst, unsigned pos, uint32_t value)
{
    char digits[10];
    unsigned count = 0U;

    do {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    while ((count != 0U) && (pos < LINE_SIZE)) {
        dst[pos++] = digits[--count];
    }
    return pos;
}

/* 固定一位小数：125 -> "12.5"，-55 -> "-5.5" */
static unsigned append_tenths(char *dst, unsigned pos, int value10)
{
    uint32_t magnitude = (uint32_t)((value10 < 0) ? -value10 : value10);

    if (value10 < 0) {
        if (pos < LINE_SIZE) dst[pos++] = '-';
    }
    pos = append_uint(dst, pos, magnitude / 10U);
    if (pos < LINE_SIZE) dst[pos++] = '.';
    pos = append_uint(dst, pos, magnitude % 10U);
    return pos;
}

void Telemetry_Bind(const TelemetryPort *source)
{
    if (source) port = *source;
}

unsigned Telemetry_Pending(void) { return (head + RING_SIZE - tail) % RING_SIZE; }
uint32_t Telemetry_Dropped(void) { return dropped; }

/* Whole messages only: a line that does not fit is dropped, never truncated,
   so the PC never has to resynchronise in the middle of a message. */
static void push(const char *text, unsigned length)
{
    if (length + Telemetry_Pending() + 1U > RING_SIZE) {
        ++dropped;
        return;
    }
    for (unsigned i = 0; i < length; ++i) {
        ring[head] = (uint8_t)text[i];
        head = (head + 1U) % RING_SIZE;
    }
}

void Telemetry_Flush(void)
{
    while ((tail != head) && port.write && (!port.ready || port.ready())) {
        port.write(ring[tail]);
        tail = (tail + 1U) % RING_SIZE;
    }
}

void Telemetry_Boot(unsigned version)
{
    char line[LINE_SIZE];
    unsigned n = 0U;

    n = append_text(line, n, "BOOT,STATION,");
    n = append_uint(line, n, version);
    n = append_text(line, n, "\n");
    push(line, n);
}

void Telemetry_Env(uint32_t sequence, int temperature10, int humidity10)
{
    char line[LINE_SIZE];
    unsigned n = 0U;

    n = append_text(line, n, "ENV,");
    n = append_uint(line, n, sequence);
    n = append_text(line, n, ",");
    n = append_tenths(line, n, temperature10);
    n = append_text(line, n, ",");
    n = append_tenths(line, n, humidity10);
    n = append_text(line, n, ",OK\n");
    push(line, n);
}

void Telemetry_Error(unsigned code)
{
    char line[LINE_SIZE];
    unsigned n = 0U;

    n = append_text(line, n, "ERR,DHT11,");
    n = append_uint(line, n, (uint32_t)code);
    n = append_text(line, n, "\n");
    push(line, n);
}

void Telemetry_Ack(uint32_t bytes)
{
    char line[LINE_SIZE];
    unsigned n = 0U;

    n = append_text(line, n, "ACK,");
    n = append_uint(line, n, bytes);
    n = append_text(line, n, "\n");
    push(line, n);
}

void Telemetry_Time(bool accepted)
{
    char line[LINE_SIZE];
    unsigned n = 0U;

    n = append_text(line, n, accepted ? "TIME,OK\n" : "TIME,INVALID\n");
    push(line, n);
}
