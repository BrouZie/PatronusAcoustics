#include "clock.h"
#include "types.h"

#include <stdio.h>

//----- Scaffolding -----//
typedef struct
{
    const char* name;
    uint64_t    delta_cycles;
    uint32_t    hits;
    uint32_t    start;
    uint32_t    end;
    uint32_t    hz;
} BenchZone;

typedef struct
{
    const char* name;
    uint32_t    start;
    uint32_t    end;
    uint32_t    hz;
} FrameTimer;
//-----------------------//

global uint32_t    StartupClockSpeedHz;

global const char* BenchName;
global uint32_t    BenchStart;
global uint32_t    BenchEnd;
global uint64_t    BenchTotalDeltaCycles;
global uint32_t    Hits;

global const char* FrameTimerName;
global uint32_t    FrameTimerStart;
global uint32_t    FrameTimerEnd;

void     clock_delay_ms(uint32_t delay) { HAL_Delay(delay); }
uint32_t clock_millis() { return HAL_GetTick(); }

internal void enable_timing()
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    StartupClockSpeedHz = SystemCoreClock;
}

internal void present_report(const char* name, uint32_t delta_cycles, size_t iterations)
{
    float32_t avg_time = ((delta_cycles * 1000.0f) / StartupClockSpeedHz) / (float32_t)iterations;
    float32_t avg_fps  = (StartupClockSpeedHz * (float32_t)iterations) / delta_cycles;
    float32_t avg_mcpf = (delta_cycles / 1000000.0f) / (float32_t)iterations;
    printf("%s: %.02fms/f, %.02ff/s, %.02fmc/f\r\n", name, avg_time, avg_fps, avg_mcpf);
}

void BENCHMARK_INIT(const char* name)
{
    enable_timing();
    BenchName = name;
}

void BENCHMARK_BEGIN()
{
    BenchStart = DWT->CYCCNT;
}

void BENCHMARK_END()
{
    BenchEnd = DWT->CYCCNT;
    uint32_t delta_cycles = BenchEnd - BenchStart;
    BenchTotalDeltaCycles += delta_cycles;
    Hits++;
}

void BENCHMARK_REPORT()
{
    present_report(BenchName, BenchTotalDeltaCycles, Hits);
    BenchTotalDeltaCycles = 0;
    Hits = 0;
}

void FRAME_TIMER_INIT(const char* name)
{
    enable_timing();
    FrameTimerName = name;
    FrameTimerStart = DWT->CYCCNT;
}

void FRAME_TIMER_LAP()
{
    FrameTimerEnd = DWT->CYCCNT;
    uint32_t delta_cycles = FrameTimerEnd - FrameTimerStart;
    present_report(FrameTimerName, delta_cycles, 1);
    FrameTimerStart = FrameTimerEnd;
}

HAL_StatusTypeDef clock_to_hsi_vos3(void)
{
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|
                RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;      // 64 MHz
  RCC_ClkInitStruct.SYSCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_HCLK_DIV1;             // 64 MHz
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;             // 32 MHz
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK) return HAL_ERROR;

  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE3) != HAL_OK) return HAL_ERROR;
  while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK) return HAL_ERROR;

  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_NONE;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_OFF;                 // optional: saves PLL1 current
  return HAL_RCC_OscConfig(&RCC_OscInitStruct);
}

HAL_StatusTypeDef clock_to_pll_vos0(void)
{
  // 1. Raise core voltage BEFORE raising the clock
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE0) != HAL_OK)
    return HAL_ERROR;
  while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  // 2. Turn PLL1 back on: 8 MHz / 4 * 275 = 550 MHz
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_NONE;   // HSE is still running
  RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 200;
  RCC_OscInitStruct.PLL.PLLP = 1;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE    = RCC_PLL1VCIRANGE_1;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;            // VCO = 550 MHz
  RCC_OscInitStruct.PLL.PLLFRACN  = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) return HAL_ERROR;   // waits for lock

  // 3. Switch SYSCLK to PLL with the original dividers and 3 WS
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|
                RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_HCLK_DIV2;     // HCLK 275 MHz
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;     // 137.5 MHz
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;
  return HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3);
}
