#include "stm32f4xx.h"

uint32_t SystemCoreClock = 16000000U; // Default HSI 16 MHz

extern "C" void SystemInit(void) {
    // Enable FPU full access (CP10 and CP11) on Cortex-M4F
    SCB->CPACR |= ((3UL << (10U * 2U)) | (3UL << (11U * 2U)));
    __DSB();
    __ISB();
}

extern "C" void SystemCoreClockUpdate(void) {
    SystemCoreClock = 16000000U;
}
