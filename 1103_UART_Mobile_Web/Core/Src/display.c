#include "display.h"
#include "fonts.h"
#include <stdbool.h>

enum { WHITE = 0xFFFF, BLUE = 0x001F, NAVY = 0x0011, RED = 0xB800, GREEN = 0xCFF6 };
static const char *const weekdays[] = {"Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday"};
static const char *const states[] = {"WAIT","OK","TIMEOUT","TIMING ERROR","CHECKSUM ERROR"};

#define WEEKDAY_COUNT (sizeof weekdays / sizeof weekdays[0])
#define STATE_COUNT   (sizeof states / sizeof states[0])

/* ---------------------------------------------------------------------------
 * 手写格式化：原来这里每刷新一次就要调用 5 次 snprintf/strcpy/strlen。
 * Display_Update 在主循环里反复执行，newlib 的 printf 家族既占 Flash
 * （会连带把 vfprintf 链接进来），又比"拼字符串"慢得多。下面几个小函数
 * 覆盖了本文件需要的全部格式：定宽数字、十进制数、一位小数和纯文本。
 * ------------------------------------------------------------------------ */
static char *put_text(char *dst, const char *src)
{
    while (*src != '\0') {
        *dst++ = *src++;
    }
    return dst;
}

static char *put_uint(char *dst, unsigned value)
{
    char digits[10];
    unsigned count = 0U;

    do {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    while (count != 0U) {
        *dst++ = digits[--count];
    }
    return dst;
}

static char *put_fixed2(char *dst, unsigned value)
{
    *dst++ = (char)('0' + ((value / 10U) % 10U));
    *dst++ = (char)('0' + (value % 10U));
    return dst;
}

static char *put_fixed4(char *dst, unsigned value)
{
    *dst++ = (char)('0' + ((value / 1000U) % 10U));
    *dst++ = (char)('0' + ((value / 100U) % 10U));
    *dst++ = (char)('0' + ((value / 10U) % 10U));
    *dst++ = (char)('0' + (value % 10U));
    return dst;
}

static void put_end(char *dst)
{
    *dst = '\0';
}

static unsigned text_len(const char *s)
{
    unsigned n = 0U;
    while (s[n] != '\0') ++n;
    return n;
}

/* "12:34:56" */
static void format_clock(char *buf, Clock c)
{
    char *p = buf;
    p = put_fixed2(p, c.hour);   *p++ = ':';
    p = put_fixed2(p, c.minute); *p++ = ':';
    p = put_fixed2(p, c.second);
    put_end(p);
}

/* "2026-11-28  Saturday" */
static void format_date(char *buf, Clock c)
{
    /* weekday 来自协议，越界时退回 Monday，避免数组越界读 */
    unsigned index = ((c.weekday >= 1U) && (c.weekday <= WEEKDAY_COUNT))
                   ? (unsigned)(c.weekday - 1U) : 0U;

    char *p = buf;
    p = put_fixed4(p, 2000U + c.year); *p++ = '-';
    p = put_fixed2(p, c.month);        *p++ = '-';
    p = put_fixed2(p, c.day);
    *p++ = ' ';
    *p++ = ' ';
    p = put_text(p, weekdays[index]);
    put_end(p);
}

/* "Temp: -5.5 C" / "Humi: 54.0 %RH" */
static void format_tenths(char *buf, const char *label, int value10, const char *unit)
{
    unsigned magnitude = (unsigned)((value10 < 0) ? -value10 : value10);
    char *p = put_text(buf, label);

    if (value10 < 0) {
        *p++ = '-';
    }
    p = put_uint(p, magnitude / 10U);
    *p++ = '.';
    *p++ = (char)('0' + (magnitude % 10U));
    p = put_text(p, unit);
    put_end(p);
}

static void format_state(char *buf, unsigned status)
{
    unsigned index = (status < STATE_COUNT) ? status : 0U;
    char *p = put_text(buf, "DHT11: ");
    p = put_text(p, states[index]);
    put_end(p);
}

static void fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    Panel_Window(x,y,w,h);
    for (unsigned i = 0; i < w*h; ++i) Panel_Pixel(color);
}

/* Each row is padded to whole bytes, most significant pixel first. */
static void text(unsigned x, unsigned y, const char *s, const sFONT *font,
                 unsigned w, unsigned h, uint16_t fg, uint16_t bg)
{
    unsigned stride = (font->Width + 7U) / 8U;
    for (; *s; ++s, x += w) {
        const uint8_t *glyph = font->table + ((unsigned)*s - ' ') * font->Height * stride;
        Panel_Window(x,y,w,h);
        for (unsigned row = 0; row < h; ++row) {
            const uint8_t *bits = glyph + (row * font->Height / h) * stride;
            for (unsigned col = 0; col < w; ++col) {
                unsigned bit = col * font->Width / w;
                Panel_Pixel(bits[bit/8] & (0x80U >> (bit%8)) ? fg : bg);
            }
        }
    }
}

static void centered(unsigned y, const char *s)
{
    text((320U - text_len(s)*Font16.Width)/2U,y,s,&Font16,Font16.Width,16,NAVY,WHITE);
}

void Display_Init(void)
{
    Panel_Init();
    fill(0,0,320,120,WHITE);
    fill(0,120,320,120,BLUE);
    centered(24,"USART Clock + DHT11 Monitor");
}

void Display_Update(Clock c, Climate sensor)
{
    static bool drawn;
    static Clock old;
    static Climate previous;
    char buf[40];
    if (!drawn || c.hour != old.hour || c.minute != old.minute || c.second != old.second) {
        format_clock(buf, c);
        text(80,64,buf,&Font16,20,32,RED,GREEN);
    }
    if (!drawn || c.year != old.year || c.month != old.month || c.day != old.day || c.weekday != old.weekday) {
        format_date(buf, c);
        fill(0,100,320,16,WHITE);
        centered(100,buf);
    }
    if (!drawn || sensor.valid != previous.valid || sensor.temperature10 != previous.temperature10 ||
        sensor.humidity10 != previous.humidity10) {
        if (sensor.valid) format_tenths(buf, "Temp: ", sensor.temperature10, " C");
        else put_text(buf, "Temp: --.- C");
        fill(0,120,320,24,BLUE);
        text(8,120,buf,&Font24,Font24.Width,24,WHITE,BLUE);
        if (sensor.valid) format_tenths(buf, "Humi: ", sensor.humidity10, " %RH");
        else put_text(buf, "Humi: --.- %RH");
        fill(0,144,320,24,BLUE);
        text(8,144,buf,&Font24,Font24.Width,24,WHITE,BLUE);
    }
    if (!drawn || sensor.status != previous.status) {
        format_state(buf, sensor.status);
        fill(0,208,320,16,BLUE);
        text(8,208,buf,&Font16,Font16.Width,16,WHITE,BLUE);
    }
    old = c;
    previous = sensor;
    drawn = true;
}
