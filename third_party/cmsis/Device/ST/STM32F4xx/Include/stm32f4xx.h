#pragma once

#if defined(STM32F405xx)
  #include "stm32f405xx.h"
#else
  #error "Please define target STM32F4 device (e.g., STM32F405xx)"
#endif
