/* Compile with the production parser, clock, decoder, fonts, LCD renderer and
   telemetry sender. Only the panel memory and the USART sink are substituted,
   so the assertions cover the code that ships in the firmware. */
#include "display.h"
#include "telemetry.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static uint16_t pixels[240][320], monday[16][320], saved[48][320];
static unsigned x0, y0, width, height, index_in_window;

void Panel_Init(void) {}
void Panel_Window(unsigned x, unsigned y, unsigned w, unsigned h)
{
    assert(x + w <= 320 && y + h <= 240 && w && h);
    x0 = x; y0 = y; width = w; height = h; index_in_window = 0;
}
void Panel_Pixel(uint16_t c)
{
    assert(index_in_window < width * height);
    pixels[y0 + index_in_window / width][x0 + index_in_window % width] = c;
    ++index_in_window;
}

/* ---- USART substitute -------------------------------------------------- */
static char wire[512];
static unsigned wire_len;
static bool tx_ready = true;
static bool tx_is_drained(void) { return tx_ready; }
static void tx_sink(uint8_t byte)
{
    assert(wire_len < sizeof wire);
    wire[wire_len++] = (char)byte;
}
static const TelemetryPort test_port = { tx_sink, tx_is_drained };

static void wire_clear(void) { wire_len = 0; }
static bool wire_has(const char *line) { return strstr(wire, line) != NULL; }

/* ---- packet sender ----------------------------------------------------- */
static unsigned send(Receiver *rx, Clock *c, const uint8_t *bytes, unsigned n)
{
    unsigned accepted = 0;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t before = rx->bytes;
        if (Clock_Receive(rx, bytes[i], c) == CLOCK_TIME_OK) ++accepted;
        assert(rx->bytes == before + 1);
    }
    return accepted;
}

static void photo(const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f);
    fprintf(f, "P6\n320 240\n255\n");
    for (unsigned y = 0; y < 240; ++y) for (unsigned x = 0; x < 320; ++x) {
        unsigned c = pixels[y][x];
        fputc((int)(((c >> 11) * 255) / 31), f);
        fputc((int)((((c >> 5) & 63) * 255) / 63), f);
        fputc((int)(((c & 31) * 255) / 31), f);
    }
    fclose(f);
}

static void feed_sensor(DhtFrame *f, const uint8_t *bytes)
{
    Dht_Edge(f, true, 1); Dht_Edge(f, false, 30);
    Dht_Edge(f, true, 80); Dht_Edge(f, false, 80);
    for (unsigned i = 0; i < 40; ++i) {
        Dht_Edge(f, true, 50);
        Dht_Edge(f, false, (bytes[i / 8] & (0x80U >> (i % 8))) ? 70 : 26);
    }
    assert(f->phase == FRAME_DONE && f->bits == 40 && !memcmp(f->bytes, bytes, 5));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    uint8_t normal[] = {26, 11, 28, 6, 9, 41, 33};
    Receiver rx = {0};
    Clock c = {0}, zero = {0};

    /* --- T2: a group is committed only on its seventh good byte -------- */
    assert(send(&rx, &c, normal, 6) == 0 && !memcmp(&c, &zero, sizeof c));
    assert(rx.position == 6 && rx.bytes == 6);
    assert(send(&rx, &c, normal + 6, 1) == 1);
    assert(c.year == 26 && c.hour == 9 && c.second == 33 && rx.position == 0);
    puts("T2 PASS: split 6+1, one ACK per byte, commit on byte 7");

    /* --- invalid groups never reach the clock ------------------------- */
    uint8_t invalid[][7] = {
        {26, 13, 28, 6, 9, 41, 33},  /* month 13: field check, dropped byte */
        {26, 2, 30, 1, 9, 41, 33},   /* 30 February: calendar check */
        {26, 11, 28, 0, 9, 41, 33},  /* weekday 0 */
        {26, 4, 31, 1, 0, 0, 0},     /* 31 April */
        {26, 1, 1, 8, 0, 0, 0},      /* weekday 8 */
        {26, 1, 1, 1, 24, 0, 0},     /* hour 24 */
        {26, 1, 1, 1, 0, 60, 0},     /* minute 60 */
        {26, 1, 1, 1, 0, 0, 60},     /* second 60 */
        {100, 1, 1, 1, 0, 0, 0},     /* year 2100 is out of range */
        {26, 0, 1, 1, 0, 0, 0},      /* month 0 */
        {26, 1, 0, 1, 0, 0, 0},      /* day 0 */
    };
    Clock original = c;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        assert(send(&rx, &c, invalid[i], 7) == 0 && !memcmp(&c, &original, sizeof c));
    puts("T3/T4/T5 PASS: 11 rejected groups, clock unchanged, every byte acknowledged");

    /* --- self-synchronisation: 1..6 stray bytes then a probe run ------ */
    for (unsigned stray = 1; stray <= 6; ++stray) {
        Receiver fresh = {0};
        Clock target = {0};
        uint8_t noise[6] = {1, 2, 3, 4, 5, 6};
        send(&fresh, &target, noise, stray);          /* plausible leftovers */
        uint8_t probes[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        assert(send(&fresh, &target, probes, 8) == 0);
        assert(fresh.position == 0);
        assert(send(&fresh, &target, normal, 7) == 1 && target.hour == 9);
    }
    puts("T-resync PASS: 1..6 stray bytes cleared by 0xFF probes, frame accepted");

    /* --- padding can never be mistaken for a date -------------------- */
    Receiver pad = {0};
    Clock guarded = {0};
    uint8_t blanks[7] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    assert(send(&pad, &guarded, blanks, 7) == 0 && !memcmp(&guarded, &zero, sizeof guarded));
    assert(pad.position == 0);
    puts("T-padding PASS: 0xFF run never commits (0x00 would pass year/hour/minute)");

    /* --- leap years --------------------------------------------------- */
    uint8_t leap[] = {0, 2, 29, 1, 0, 0, 0};
    assert(send(&rx, &c, leap, 7) == 1);
    uint8_t not_leap[] = {99, 2, 29, 1, 0, 0, 0};
    assert(send(&rx, &c, not_leap, 7) == 0);
    puts("T-leap PASS: 2000-02-29 accepted, 2099-02-29 rejected");

    /* --- software clock ---------------------------------------------- */
    c = (Clock){26, 11, 28, 6, 0, 0, 0};
    for (unsigned i = 0; i < 10; ++i) Clock_Tick(&c);
    assert(c.second == 10);
    c.hour = 23; c.minute = 59; c.second = 59;
    Clock_Tick(&c);
    assert(c.day == 28 && c.weekday == 6 && !c.hour && !c.minute && !c.second);
    puts("T7 logic PASS: tick steps seconds, midnight keeps date and weekday");

    /* --- forty frames, 280 bytes ------------------------------------- */
    Receiver many = {0};
    Clock ticked = {0};
    for (unsigned i = 0; i < 40; ++i) {
        normal[6] = (uint8_t)i;
        assert(send(&many, &ticked, normal, 7) == 1 && ticked.second == i);
    }
    assert(many.bytes == 280 && many.position == 0);
    puts("T8 logic PASS: 40 frames accepted, 280 bytes acknowledged");

    Clock_Adjust(&ticked, 0); Clock_Adjust(&ticked, 1); Clock_Adjust(&ticked, 2);
    assert(ticked.hour == 10 && ticked.minute == 42 && ticked.second == 40);
    puts("T9 logic PASS: hour, minute and second adjusted independently");

    /* --- telemetry lines --------------------------------------------- */
    Telemetry_Bind(&test_port);
    Telemetry_Boot(2);
    Telemetry_Env(7, 208, 630);
    Telemetry_Env(8, -55, 300);
    Telemetry_Error(2);
    Telemetry_Ack(41);
    Telemetry_Time(true);
    Telemetry_Time(false);
    Telemetry_Flush();
    assert(wire_has("BOOT,STATION,2\n"));
    assert(wire_has("ENV,7,20.8,63.0,OK\n"));
    assert(wire_has("ENV,8,-5.5,30.0,OK\n"));
    assert(wire_has("ERR,DHT11,2\n"));
    assert(wire_has("ACK,41\n"));
    assert(wire_has("TIME,OK\n") && wire_has("TIME,INVALID\n"));
    assert(wire[wire_len - 1] == '\n');
    puts("T-line PASS: BOOT, ENV (both signs), ERR, ACK and both TIME replies");

    /* --- a blocked USART drops whole messages, never half of one ----- */
    wire_clear();
    tx_ready = false;
    for (unsigned i = 0; i < 200; ++i) Telemetry_Env(i, 200, 600);
    assert(Telemetry_Dropped() > 0);
    assert(Telemetry_Pending() < 256);
    tx_ready = true;
    Telemetry_Flush();
    assert(Telemetry_Pending() == 0);
    assert(wire_len > 0 && wire[wire_len - 1] == '\n');
    for (unsigned i = 0, start = 0; i < wire_len; ++i)
        if (wire[i] == '\n') {
            assert(i > start + 3 && !strncmp(&wire[start], "ENV,", 4));
            start = i + 1;
        }
    puts("T-drop PASS: 200 messages on a stuck link, whole lines only, no truncation");

    /* --- DHT and panel ------------------------------------------------ */
    uint8_t b[] = {53, 0, 16, 1, 70};
    DhtFrame f = {0};
    Climate s = {0};
    feed_sensor(&f, b);
    Dht_Decode(&s, f.bytes);
    assert(s.valid && s.temperature10 == 161 && s.humidity10 == 530 && s.status == DHT_OK);
    Display_Init();
    Display_Update(ticked, s);
    photo(argv[1]);
    memcpy(saved, &pixels[120], sizeof saved);
    b[4]++;
    Dht_Decode(&s, b);
    Display_Update(ticked, s);
    assert(s.status == DHT_CHECKSUM && s.temperature10 == 161 && s.humidity10 == 530);
    assert(!memcmp(saved, &pixels[120], sizeof saved));
    b[3] = 0x81;
    b[4] = (uint8_t)(b[0] + b[1] + b[2] + b[3]);
    Dht_Decode(&s, b);
    assert(s.temperature10 == -161);
    f = (DhtFrame){0};
    Dht_Edge(&f, false, 30);
    Dht_Edge(&f, true, 5);
    assert(f.phase == FRAME_BAD);
    puts("DHT logic PASS: 40 pulses, checksum, kept readings, signed value, bad width");

    ticked.weekday = 1;
    Display_Update(ticked, s);
    memcpy(monday, &pixels[100], sizeof monday);
    ticked.weekday = 3;
    Display_Update(ticked, s);
    assert(memcmp(monday, &pixels[100], sizeof monday));
    ticked.weekday = 1;
    Display_Update(ticked, s);
    assert(!memcmp(monday, &pixels[100], sizeof monday));
    puts("T6 framebuffer PASS: Wednesday -> Monday matches all 5120 reference pixels");
    return 0;
}
