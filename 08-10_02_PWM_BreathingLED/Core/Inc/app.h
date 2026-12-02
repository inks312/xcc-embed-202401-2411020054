#pragma once
/* Set LAB3_PROFILE to BASELINE, ARR_TEST or FAST_BLINK. */
#define BASELINE   0
#define ARR_TEST   1
#define FAST_BLINK 2
#ifndef LAB3_PROFILE
#define LAB3_PROFILE BASELINE
#endif

/* ---------------------------------------------------------------------------
 * 时间参数一律用毫秒描述，实际节拍数由 TIM6 当前的 PSC/ARR 在运行时换算。
 * 这样把 ARR 从 999 改成 1999（节拍 1 ms -> 2 ms）只会改变计时分辨率，
 * 不会连带把按键消抖时长和闪烁周期也拉长一倍。
 * ------------------------------------------------------------------------ */
#define LAB3_DEBOUNCE_MS     20u    /* 按键需连续保持 20 ms 才确认按下 */
#define LAB3_RELEASE_MS      20u    /* 连续 20 ms 为高才允许下一次触发 */
#define LAB3_HALF_PERIOD_MS  500u   /* 基础版：亮 500 ms / 灭 500 ms */
#define LAB3_FAST_HALF_MS    200u   /* 快速版：亮 200 ms / 灭 200 ms */

/* ---------------------------------------------------------------------------
 * 中断优先级：Cortex-M 中数值越小优先级越高。
 * 按键给到较高优先级，保证按下沿不会因为 TIM6 回调或主循环刷新而被推迟。
 * ------------------------------------------------------------------------ */
#define LAB3_IRQ_PRIO_KEY    5u
#define LAB3_IRQ_PRIO_TIM6   6u

void App_Start(void);
void App_Run(void);

/* 致命错误：LED 快闪（约 60 ms 翻转一次），便于现场直接看出固件跑飞。 */
void App_Fatal(void);
