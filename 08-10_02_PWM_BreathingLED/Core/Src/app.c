#include "app.h"
#include "tim.h"
#include <stdbool.h>

#if LAB3_PROFILE == FAST_BLINK
#define HALF_PERIOD_MS LAB3_FAST_HALF_MS
#else
#define HALF_PERIOD_MS LAB3_HALF_PERIOD_MS
#endif

static volatile uint32_t app_ticks;
static volatile bool key_edge;

/* 由 TIM6 的实际 PSC/ARR 换算出来的节拍数，首次使用时计算一次 */
static uint32_t debounce_ticks;
static uint32_t release_ticks;
static uint32_t half_ticks;

static void timing_init(void)
{
  uint32_t tick_ms = Tim6_TickMs();
  if (tick_ms == 0u) tick_ms = 1u;

  debounce_ticks = (LAB3_DEBOUNCE_MS + tick_ms - 1u) / tick_ms;
  release_ticks  = (LAB3_RELEASE_MS + tick_ms - 1u) / tick_ms;
  half_ticks     = (HALF_PERIOD_MS + tick_ms - 1u) / tick_ms;

  if (debounce_ticks == 0u) debounce_ticks = 1u;
  if (release_ticks == 0u) release_ticks = 1u;
  if (half_ticks == 0u) half_ticks = 1u;
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  if (pin == KEY_Pin) key_edge = true;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
  if (timer->Instance == TIM6) ++app_ticks;
}

/* 保存 PRIMASK、关中断取走并清除标志，再恢复原状态：
   多个边沿可以合并，也不会和主循环抢标志。 */
static bool take_edge(void)
{
  uint32_t mask = __get_PRIMASK();
  __disable_irq();
  bool edge = key_edge;
  key_edge = false;
  __set_PRIMASK(mask);
  return edge;
}

/* 下降沿之后开始采样：连续 debounce_ticks 次低电平才确认按下，
   连续 release_ticks 次高电平才允许下一次触发，长按只算一次。 */
static bool key_pressed(uint32_t elapsed)
{
  static bool sampling, held;
  static uint32_t low_count, high_count;

  if (take_edge()) sampling = true;
  if (!sampling) return false;

  /* 两次调用之间漏掉了节拍，采样不再连续，计数清零重新累计 */
  if (elapsed != 1u) low_count = high_count = 0;

  if (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET) {
    high_count = 0;
    if (!held && ++low_count >= debounce_ticks) {
      held = true;
      return true;
    }
  } else {
    low_count = 0;
    if (++high_count >= release_ticks) {
      sampling = held = false;
      high_count = 0;
    }
  }
  return false;
}

void App_Start(void)
{
#if LAB3_PROFILE == ARR_TEST
  __HAL_TIM_SET_AUTORELOAD(&htim6, 1999U);
#endif
  /* 必须在改写 ARR 之后再换算节拍数 */
  timing_init();

  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
  if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();
}

void App_Run(void)
{
  static bool blinking, lamp_on;
  static uint32_t last_sample, next_toggle;

  uint32_t now = app_ticks;
  uint32_t elapsed = now - last_sample;
  if (elapsed == 0U) return;
  last_sample = now;

  if (key_pressed(elapsed)) {
    blinking = !blinking;
    lamp_on = true;
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
    next_toggle = now + half_ticks;
  }

  if (!blinking) return;

  /* 状态机：到点就翻转并排下一次；如果主循环迟到，直接对齐当前时刻，
     不补发中间的翻转，避免"追赶"造成视觉抖动。 */
  if ((int32_t)(now - next_toggle) >= 0) {
    lamp_on = !lamp_on;
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin,
                      lamp_on ? GPIO_PIN_RESET : GPIO_PIN_SET);
    next_toggle = now + half_ticks;
  }
}

void App_Fatal(void)
{
  /* 不关中断地死循环：保留 SysTick，LED 以约 60 ms 周期快速翻转 */
  for (;;) {
    HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);
    for (volatile uint32_t wait = 0U; wait < 500000U; ++wait) {
      __NOP();
    }
  }
}
