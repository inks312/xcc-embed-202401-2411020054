#ifndef SENSOR_TEST_HAL_H
#define SENSOR_TEST_HAL_H
#include <stdint.h>
typedef struct { uint32_t IMR, PR; } TestExti;
typedef struct { uint32_t BSRR, OTYPER, MODER, IDR; } TestGpio;
typedef struct { uint32_t DEMCR; } TestDebug;
typedef struct { uint32_t CTRL, CYCCNT; } TestDwt;
extern TestExti *EXTI;
extern TestGpio *GPIOC;
extern TestDebug *CoreDebug;
extern TestDwt *DWT;
extern uint32_t SystemCoreClock;
uint32_t HAL_GetTick(void);
#define GPIO_PIN_13 (1U << 13)
#define GPIO_MODER_MODER13 (3U << 26)
#define GPIO_MODER_MODER13_0 (1U << 26)
#define MODIFY_REG(reg, mask, val) ((reg) = ((reg) & ~(mask)) | (val))
#define CoreDebug_DEMCR_TRCENA_Msk (1U << 24)
#define DWT_CTRL_CYCCNTENA_Msk 1U
#define __DSB() ((void)0)
#endif
