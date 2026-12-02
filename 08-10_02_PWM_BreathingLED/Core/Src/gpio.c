#include "gpio.h"
#include "app.h"

void MX_GPIO_Init(void)
{
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
  GPIO_InitTypeDef led = {0};
  led.Pin = LED_Pin;
  led.Mode = GPIO_MODE_OUTPUT_PP;
  led.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_GPIO_Port, &led);

  GPIO_InitTypeDef key = {0};
  key.Pin = KEY_Pin;
  key.Mode = GPIO_MODE_IT_FALLING;
  key.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(KEY_GPIO_Port, &key);
  __HAL_GPIO_EXTI_CLEAR_IT(KEY_Pin);
  /* 优先级用宏而不是裸数字：按键比 TIM6 高一档，保证按下沿不被定时器回调拖后 */
  HAL_NVIC_SetPriority(EXTI0_IRQn, LAB3_IRQ_PRIO_KEY, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}
