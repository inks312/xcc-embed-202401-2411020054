#include "main.h"
#include "dht.h"
#include <assert.h>
#include <stdio.h>

static TestExti exti;
static TestGpio gpio;
static TestDebug debug;
static TestDwt dwt;
TestExti *EXTI=&exti;
TestGpio *GPIOC=&gpio;
TestDebug *CoreDebug=&debug;
TestDwt *DWT=&dwt;
uint32_t SystemCoreClock=168000000;
static uint32_t ms;
uint32_t HAL_GetTick(void) { return ms; }
void HAL_GPIO_EXTI_Callback(uint16_t pin);

static void edge(bool high, unsigned us)
{
    assert(exti.IMR & GPIO_PIN_13);
    dwt.CYCCNT+=168*us;
    gpio.IDR=high ? GPIO_PIN_13 : 0;
    HAL_GPIO_EXTI_Callback(GPIO_PIN_13);
}
static void begin_capture(Climate *s, uint32_t end)
{
    ms=end+2000; Sensor_Poll(s); assert(gpio.BSRR==GPIO_PIN_13);
    ms++; Sensor_Poll(s); assert(gpio.BSRR==(GPIO_PIN_13<<16));
    ms+=19; Sensor_Poll(s); assert(!(exti.IMR & GPIO_PIN_13));
    ms++; Sensor_Poll(s); assert(exti.IMR & GPIO_PIN_13);
}
int main(void)
{
    Climate s={0};
    ms=0xFFFFFF00U; /* First 2 s interval crosses a 32-bit tick rollover. */
    Sensor_Init(); begin_capture(&s,ms);
    ms+=8; Sensor_Poll(&s); assert(s.status==DHT_TIMEOUT && !s.valid);
    begin_capture(&s,ms);
    uint8_t b[]={53,0,16,1,70};
    dwt.CYCCNT=0xFFFFF000U; /* Capture also crosses a DWT rollover. */
    edge(true,1); edge(false,30); edge(true,80); edge(false,80);
    for(unsigned i=0;i<40;++i) {
        edge(true,50); edge(false,(b[i/8] & (128U>>(i%8))) ? 70:26);
    }
    ms+=5; Sensor_Poll(&s);
    assert(s.status==DHT_OK && s.temperature10==161 && s.humidity10==530);
    begin_capture(&s,ms); ms+=8; Sensor_Poll(&s);
    assert(s.status==DHT_TIMEOUT && s.valid && s.temperature10==161 && s.humidity10==530);
    puts("T1/DHT schedule PASS: cold start, timeout, 2 s cooldown, retry, good sample, retained sample, tick wrap");
    return 0;
}
