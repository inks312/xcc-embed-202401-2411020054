#pragma once
#include "main.h"
extern TIM_HandleTypeDef htim6;
void MX_TIM6_Init(void);

/* 当前 TIM6 一个更新中断对应的毫秒数（由 PSC/ARR 现场换算）。
   改 ARR 之后调用它就能得到新的节拍长度，供上层把"毫秒"换成"节拍数"。 */
uint32_t Tim6_TickMs(void);
