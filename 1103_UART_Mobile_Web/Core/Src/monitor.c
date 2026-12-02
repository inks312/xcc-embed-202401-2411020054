#include "monitor.h"
#include "clock_protocol.h"
#include "display.h"
#include "telemetry.h"
#include "tim.h"
#include "usart.h"
#include <string.h>

/* Seven-byte protocol uses year minus 2000 and ISO weekday (Monday = 1). */
static volatile Clock clock_value = {
    .year = 26, .month = 11, .day = 28, .weekday = 6,
    .hour = 0, .minute = 0, .second = 0
};
static Climate climate;
static Receiver receiver;
static uint8_t received;
static uint8_t queue[256];
static volatile uint8_t head, tail;
static uint32_t sequence;
/* Hardware errors and ring overruns are counted, then recovered, so a pulled
   USB bridge never needs a board reset to restore the text protocol. */
volatile uint32_t monitor_rx_faults;

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
    if (uart != &huart1) return;
    uint8_t next = (uint8_t)(head + 1U);
    if (next == tail) ++monitor_rx_faults;
    else {
        queue[head] = received;
        __DMB();
        head = next;
    }
    if (HAL_UART_Receive_IT(uart,&received,1) != HAL_OK) ++monitor_rx_faults;
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
    if (uart != &huart1) return;
    ++monitor_rx_faults;
    /* Overrun, framing and noise errors leave the group open at an unknown
       offset: drop it so the next 0xFF probe lands on a boundary. */
    receiver.position = 0;
    if (uart->RxState == HAL_UART_STATE_READY) HAL_UART_Receive_IT(uart,&received,1);
}

static bool uart_ready(void) { return (USART1->SR & USART_SR_TXE) != 0; }
static void uart_write(uint8_t byte) { USART1->DR = byte; }

static void service_uart(void)
{
    Clock candidate;
    while (tail != head) {
        __DMB();
        uint8_t byte = queue[tail];
        tail++;
        ClockResult result = Clock_Receive(&receiver,byte,&candidate);
        Telemetry_Ack(receiver.bytes);
        if (result == CLOCK_TIME_OK) {
            uint32_t mask = __get_PRIMASK();
            __disable_irq();
            clock_value = candidate;
            __HAL_TIM_SET_COUNTER(&htim6,0);
            __HAL_TIM_CLEAR_FLAG(&htim6,TIM_FLAG_UPDATE);
            __set_PRIMASK(mask);
        }
        if (result != CLOCK_WAIT) Telemetry_Time(result == CLOCK_TIME_OK);
    }
}

/* 数码管挂在 FSMC Bank1 的数据总线上：写 16 位，高字节位选、低字节段选 */
#define PANEL_PORT (*(volatile uint16_t *)0x68000000UL)

static void scan_next(void)
{
    static const uint8_t codes[] = {0xC0,0xF9,0xA4,0xB0,0x99,0x92,0x82,0xF8,0x80,0x90};
    static uint8_t pos;
    static uint8_t digits[6];
    static Clock cached;
    static bool cached_valid;

    if (pos == 0) {
        Clock snapshot;
        uint32_t mask = __get_PRIMASK();
        __disable_irq();
        snapshot = clock_value;
        __set_PRIMASK(mask);

        /* 时间没变化就不重算：省掉每轮一次临界区与 6 次除法 */
        if (!cached_valid || (memcmp(&snapshot, &cached, sizeof snapshot) != 0)) {
            cached = snapshot;
            cached_valid = true;
            digits[0] = (uint8_t)(snapshot.hour / 10U);
            digits[1] = (uint8_t)(snapshot.hour % 10U);
            digits[2] = (uint8_t)(snapshot.minute / 10U);
            digits[3] = (uint8_t)(snapshot.minute % 10U);
            digits[4] = (uint8_t)(snapshot.second / 10U);
            digits[5] = (uint8_t)(snapshot.second % 10U);
        }
    }

    uint8_t pattern = codes[digits[pos]];
    if (pos == 1 || pos == 3) pattern &= 0x7F;   /* 第 2、4 位带小数点 */
    PANEL_PORT = 0xFFFF;
    PANEL_PORT = (uint16_t)(((uint16_t)(uint8_t)~(1U << pos) << 8) | pattern);
    pos = (pos + 1U) % 6U;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    if (timer == &htim6) Clock_Tick(&clock_value);
    if (timer == &htim7) scan_next();
}

static void poll_keys(uint32_t now)
{
    static uint8_t raw, stable;
    static uint32_t changed[3];
    uint8_t down = (uint8_t)(~GPIOE->IDR & 7U);
    for (unsigned i = 0; i < 3; ++i) {
        uint8_t bit = (uint8_t)(1U << i);
        if ((down ^ raw) & bit) changed[i] = now;
        if (((stable ^ down) & bit) && now-changed[i] >= 20U) {
            stable ^= bit;
            if (stable & bit) {
                uint32_t mask = __get_PRIMASK();
                __disable_irq();
                Clock_Adjust(&clock_value,i);
                __set_PRIMASK(mask);
            }
        }
    }
    raw = down;
}

void Monitor_Start(void)
{
    static const TelemetryPort uart = { uart_write, uart_ready };
    Telemetry_Bind(&uart);
    Sensor_Init();
    __HAL_TIM_CLEAR_FLAG(&htim6,TIM_FLAG_UPDATE);
    __HAL_TIM_CLEAR_FLAG(&htim7,TIM_FLAG_UPDATE);
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK || HAL_TIM_Base_Start_IT(&htim7) != HAL_OK)
        Error_Handler();
    /* Allow the LCD reset line to settle before the panel wakeup sequence. */
    HAL_Delay(150);
    Display_Init();
    if (HAL_UART_Receive_IT(&huart1,&received,1) != HAL_OK) Error_Handler();
    Telemetry_Boot(2);
    Telemetry_Flush();
}

void Monitor_Run(void)
{
    service_uart();
    Telemetry_Flush();
    poll_keys(HAL_GetTick());
    switch (Sensor_Poll(&climate)) {
    case SENSOR_MEASURED:
        Telemetry_Env(++sequence,climate.temperature10,climate.humidity10);
        break;
    case SENSOR_FAILED:
        /* Last valid reading stays on the panel and in the frame. */
        Telemetry_Error((unsigned)climate.status);
        break;
    default:
        break;
    }
    Telemetry_Flush();
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    Clock snapshot = clock_value;
    __set_PRIMASK(mask);
    Display_Update(snapshot,climate);
}
