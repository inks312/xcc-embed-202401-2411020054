#ifndef DISPLAY_H
#define DISPLAY_H
#include "clock_protocol.h"
#include "dht.h"
void Display_Init(void);
void Display_Update(Clock clock, Climate climate);
void Panel_Init(void);
void Panel_Window(unsigned x, unsigned y, unsigned w, unsigned h);
void Panel_Pixel(uint16_t color);
#endif
