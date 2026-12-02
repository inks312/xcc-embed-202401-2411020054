#include "dht.h"
#include "main.h"

static enum { IDLE, START_LOW, CAPTURE } stage;
static volatile DhtFrame frame;
static volatile uint32_t last_edge;
static uint32_t stage_ms, cycles_per_us;
#define DQ GPIO_PIN_13

void Sensor_Init(void)
{
    /* CubeMX sets both EXTI edges and the port mapping. Open drain also
       allows reading the pin while the external pull-up holds it high. */
    EXTI->IMR &= ~DQ;
    GPIOC->BSRR = DQ;
    GPIOC->OTYPER |= DQ;
    MODIFY_REG(GPIOC->MODER, GPIO_MODER_MODER13, GPIO_MODER_MODER13_0);
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    cycles_per_us = SystemCoreClock / 1000000U;
    stage_ms = HAL_GetTick();
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin != DQ || !cycles_per_us) return;
    uint32_t now = DWT->CYCCNT;
    uint32_t width = (now - last_edge) / cycles_per_us;
    last_edge = now;
    Dht_Edge(&frame, (GPIOC->IDR & DQ) != 0, width);
}

SensorEvent Sensor_Poll(Climate *sample)
{
    uint32_t now = HAL_GetTick(), elapsed = now - stage_ms;
    if (stage == IDLE) {
        if (elapsed < 2001) return SENSOR_IDLE;
        GPIOC->BSRR = (uint32_t)DQ << 16;
        stage_ms = now;
        stage = START_LOW;
    } else if (stage == START_LOW) {
        if (elapsed < 20) return SENSOR_IDLE;
        frame = (DhtFrame){0};
        last_edge = DWT->CYCCNT;
        EXTI->PR = DQ;
        EXTI->IMR |= DQ;
        GPIOC->BSRR = DQ;
        stage_ms = now;
        stage = CAPTURE;
    } else {
        if (frame.phase != FRAME_DONE && frame.phase != FRAME_BAD && elapsed < 8) return SENSOR_IDLE;
        EXTI->IMR &= ~DQ;
        __DSB();
        SensorEvent event = SENSOR_FAILED;
        if (frame.phase == FRAME_DONE) {
            uint8_t b[5];
            for (unsigned i = 0; i < 5; ++i) b[i] = frame.bytes[i];
            Dht_Decode(sample,b);
            if (sample->status == DHT_OK) event = SENSOR_MEASURED;
        } else {
            sample->status = frame.phase == FRAME_BAD ? DHT_TIMING : DHT_TIMEOUT;
        }
        stage_ms = HAL_GetTick();
        stage = IDLE;
        return event;
    }
    return SENSOR_IDLE;
}
