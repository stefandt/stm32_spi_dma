#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define __I  volatile const
#define __O  volatile
#define __IO volatile

/* System Control Block (SCB) */
typedef struct {
    __I  uint32_t CPUID;
    __IO uint32_t ICSR;
    __IO uint32_t VTOR;
    __IO uint32_t AIRCR;
    __IO uint32_t SCR;
    __IO uint32_t CCR;
    __IO uint8_t  SHP[12];
    __IO uint32_t SHCSR;
    __IO uint32_t CFSR;
    __IO uint32_t HFSR;
    __IO uint32_t DFSR;
    __IO uint32_t MMFAR;
    __IO uint32_t BFAR;
    __IO uint32_t AFSR;
    __I  uint32_t PFR[2];
    __I  uint32_t DFR;
    __I  uint32_t ADR;
    __I  uint32_t MMFR[4];
    __I  uint32_t ISAR[5];
    uint32_t      RESERVED0[5];
    __IO uint32_t CPACR;
} SCB_Type;

/* Nested Vectored Interrupt Controller (NVIC) */
typedef struct {
    __IO uint32_t ISER[8];
    uint32_t      RESERVED0[24];
    __IO uint32_t ICER[8];
    uint32_t      RESERVED1[24];
    __IO uint32_t ISPR[8];
    uint32_t      RESERVED2[24];
    __IO uint32_t ICPR[8];
    uint32_t      RESERVED3[24];
    __IO uint32_t IABR[8];
    uint32_t      RESERVED4[56];
    __IO uint8_t  IP[240];
    uint32_t      RESERVED5[644];
    __O  uint32_t STIR;
} NVIC_Type;

#define SCS_BASE   (0xE000E000UL)
#define NVIC_BASE  (SCS_BASE + 0x0100UL)
#define SCB_BASE   (SCS_BASE + 0x0D00UL)

#define SCB        ((SCB_Type *)SCB_BASE)
#define NVIC       ((NVIC_Type *)NVIC_BASE)

__attribute__((always_inline)) static inline void __DSB(void) {
    __asm volatile("dsb 0xF" ::: "memory");
}

__attribute__((always_inline)) static inline void __ISB(void) {
    __asm volatile("isb 0xF" ::: "memory");
}

__attribute__((always_inline)) static inline void __DMB(void) {
    __asm volatile("dmb 0xF" ::: "memory");
}

__attribute__((always_inline)) static inline void __WFI(void) {
    __asm volatile("wfi");
}

__attribute__((always_inline)) static inline void __enable_irq(void) {
    __asm volatile("cpsie i" ::: "memory");
}

__attribute__((always_inline)) static inline void __disable_irq(void) {
    __asm volatile("cpsid i" ::: "memory");
}

static inline void NVIC_SetPriority(int32_t irqn, uint32_t priority) {
    if (irqn >= 0) {
        NVIC->IP[static_cast<uint32_t>(irqn)] = static_cast<uint8_t>((priority << 4U) & 0xFFU);
    } else {
        SCB->SHP[(static_cast<uint32_t>(irqn) & 0xFU) - 4U] =
            static_cast<uint8_t>((priority << 4U) & 0xFFU);
    }
}

static inline void NVIC_EnableIRQ(int32_t irqn) {
    if (irqn >= 0) {
        const uint32_t idx = static_cast<uint32_t>(irqn);
        NVIC->ISER[idx >> 5U] = (1UL << (idx & 0x1FU));
    }
}

static inline void NVIC_DisableIRQ(int32_t irqn) {
    if (irqn >= 0) {
        const uint32_t idx = static_cast<uint32_t>(irqn);
        NVIC->ICER[idx >> 5U] = (1UL << (idx & 0x1FU));
        __DSB();
        __ISB();
    }
}

static inline void NVIC_ClearPendingIRQ(int32_t irqn) {
    if (irqn >= 0) {
        const uint32_t idx = static_cast<uint32_t>(irqn);
        NVIC->ICPR[idx >> 5U] = (1UL << (idx & 0x1FU));
    }
}

#ifdef __cplusplus
}
#endif
