#include "tim.h"
#include "app.h"

TIM_HandleTypeDef htim6;

void MX_TIM6_Init(void)
{
  __HAL_RCC_TIM6_CLK_ENABLE();
  htim6.Instance = TIM6;
  htim6.Init.Prescaler = 83;
  htim6.Init.Period = 999;
  if (HAL_TIM_Base_Init(&htim6) != HAL_OK) Error_Handler();
  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  HAL_NVIC_SetPriority(TIM6_DAC_IRQn, LAB3_IRQ_PRIO_TIM6, 0);
  HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
}

uint32_t Tim6_TickMs(void)
{
  /* 定时器时钟 84 MHz = 84 个计数 1 µs。
     读硬件寄存器而不是 Init 结构体，这样 __HAL_TIM_SET_AUTORELOAD()
     在运行时改过的 ARR 也能被正确反映。 */
  uint32_t prescaler = (uint32_t)htim6.Instance->PSC + 1u;
  uint32_t period    = (uint32_t)htim6.Instance->ARR + 1u;
  uint32_t micros    = (prescaler * period) / 84u;

  return (micros + 500u) / 1000u;
}
