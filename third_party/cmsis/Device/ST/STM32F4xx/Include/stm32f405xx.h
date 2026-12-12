#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NonMaskableInt_IRQn   = -14,
    MemoryManagement_IRQn = -12,
    BusFault_IRQn         = -11,
    UsageFault_IRQn       = -10,
    SVCall_IRQn           = -5,
    DebugMonitor_IRQn     = -4,
    PendSV_IRQn           = -2,
    SysTick_IRQn          = -1,
    EXTI0_IRQn            = 6,
    SPI1_IRQn             = 35,
    DMA2_Stream0_IRQn     = 56,
    DMA2_Stream3_IRQn     = 59,
} IRQn_Type;

#include "core_cm4.h"
#include "system_stm32f4xx.h"

/* Peripheral Memory Map (RM0090) */
#define PERIPH_BASE           (0x40000000UL)
#define APB1PERIPH_BASE       (PERIPH_BASE)
#define APB2PERIPH_BASE       (PERIPH_BASE + 0x00010000UL)
#define AHB1PERIPH_BASE       (PERIPH_BASE + 0x00020000UL)

#define GPIOA_BASE            (AHB1PERIPH_BASE + 0x0000UL)
#define RCC_BASE              (AHB1PERIPH_BASE + 0x3800UL)
#define DMA2_BASE             (AHB1PERIPH_BASE + 0x6400UL)
#define DMA2_Stream0_BASE     (DMA2_BASE + 0x010UL)
#define DMA2_Stream3_BASE     (DMA2_BASE + 0x058UL)

#define SPI1_BASE             (APB2PERIPH_BASE + 0x3000UL)
#define SYSCFG_BASE           (APB2PERIPH_BASE + 0x3800UL)
#define EXTI_BASE             (APB2PERIPH_BASE + 0x3C00UL)

/* RCC */
typedef struct {
    __IO uint32_t CR;
    __IO uint32_t PLLCFGR;
    __IO uint32_t CFGR;
    __IO uint32_t CIR;
    __IO uint32_t AHB1RSTR;
    __IO uint32_t AHB2RSTR;
    __IO uint32_t AHB3RSTR;
    uint32_t      RESERVED0;
    __IO uint32_t APB1RSTR;
    __IO uint32_t APB2RSTR;
    uint32_t      RESERVED1[2];
    __IO uint32_t AHB1ENR;
    __IO uint32_t AHB2ENR;
    __IO uint32_t AHB3ENR;
    uint32_t      RESERVED2;
    __IO uint32_t APB1ENR;
    __IO uint32_t APB2ENR;
} RCC_TypeDef;

/* GPIO */
typedef struct {
    __IO uint32_t MODER;
    __IO uint32_t OTYPER;
    __IO uint32_t OSPEEDR;
    __IO uint32_t PUPDR;
    __IO uint32_t IDR;
    __IO uint32_t ODR;
    __IO uint32_t BSRR;
    __IO uint32_t LCKR;
    __IO uint32_t AFR[2];
} GPIO_TypeDef;

/* SYSCFG */
typedef struct {
    __IO uint32_t MEMRMP;
    __IO uint32_t PMC;
    __IO uint32_t EXTICR[4];
    uint32_t      RESERVED[2];
    __IO uint32_t CMPCR;
} SYSCFG_TypeDef;

/* EXTI */
typedef struct {
    __IO uint32_t IMR;
    __IO uint32_t EMR;
    __IO uint32_t RTSR;
    __IO uint32_t FTSR;
    __IO uint32_t SWIER;
    __IO uint32_t PR;
} EXTI_TypeDef;

/* SPI */
typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t SR;
    __IO uint32_t DR;
    __IO uint32_t CRCPR;
    __IO uint32_t RXCRCR;
    __IO uint32_t TXCRCR;
    __IO uint32_t I2SCFGR;
    __IO uint32_t I2SPR;
} SPI_TypeDef;

/* DMA Controller & Stream */
typedef struct {
    __IO uint32_t LISR;
    __IO uint32_t HISR;
    __IO uint32_t LIFCR;
    __IO uint32_t HIFCR;
} DMA_TypeDef;

typedef struct {
    __IO uint32_t CR;
    __IO uint32_t NDTR;
    __IO uint32_t PAR;
    __IO uint32_t M0AR;
    __IO uint32_t M1AR;
    __IO uint32_t FCR;
} DMA_Stream_TypeDef;

#define RCC           ((RCC_TypeDef *)RCC_BASE)
#define GPIOA         ((GPIO_TypeDef *)GPIOA_BASE)
#define SYSCFG        ((SYSCFG_TypeDef *)SYSCFG_BASE)
#define EXTI          ((EXTI_TypeDef *)EXTI_BASE)
#define SPI1          ((SPI_TypeDef *)SPI1_BASE)
#define DMA2          ((DMA_TypeDef *)DMA2_BASE)
#define DMA2_Stream0  ((DMA_Stream_TypeDef *)DMA2_Stream0_BASE)
#define DMA2_Stream3  ((DMA_Stream_TypeDef *)DMA2_Stream3_BASE)

/* Bit definitions */
#define RCC_AHB1ENR_GPIOAEN       (1UL << 0)
#define RCC_AHB1ENR_DMA2EN        (1UL << 22)
#define RCC_APB2ENR_SPI1EN        (1UL << 12)
#define RCC_APB2ENR_SYSCFGEN      (1UL << 14)

#define SPI_CR1_CPHA              (1UL << 0)
#define SPI_CR1_CPOL              (1UL << 1)
#define SPI_CR1_MSTR              (1UL << 2)
#define SPI_CR1_BR_Pos            (3U)
#define SPI_CR1_SPE               (1UL << 6)
#define SPI_CR1_SSI               (1UL << 8)
#define SPI_CR1_SSM               (1UL << 9)

#define SPI_CR2_RXDMAEN           (1UL << 0)
#define SPI_CR2_TXDMAEN           (1UL << 1)

#define SPI_SR_RXNE               (1UL << 0)
#define SPI_SR_TXE                (1UL << 1)
#define SPI_SR_BSY                (1UL << 7)

#define DMA_SxCR_EN               (1UL << 0)
#define DMA_SxCR_TCIE             (1UL << 4)
#define DMA_SxCR_DIR_Pos          (6U)
#define DMA_SxCR_MINC             (1UL << 10)
#define DMA_SxCR_PL_Pos           (16U)
#define DMA_SxCR_CHSEL_Pos        (25U)

#define DMA_LISR_TCIF0            (1UL << 5)
#define DMA_LISR_TCIF3            (1UL << 27)
#define DMA_LIFCR_CTCIF0          (1UL << 5)
#define DMA_LIFCR_CTEIF0          (1UL << 3)
#define DMA_LIFCR_CDMEIF0         (1UL << 2)
#define DMA_LIFCR_CFEIF0          (1UL << 0)
#define DMA_LIFCR_CTCIF3          (1UL << 27)
#define DMA_LIFCR_CTEIF3          (1UL << 25)
#define DMA_LIFCR_CDMEIF3         (1UL << 24)
#define DMA_LIFCR_CFEIF3          (1UL << 22)

#define EXTI_IMR_MR0              (1UL << 0)
#define EXTI_RTSR_TR0             (1UL << 0)
#define EXTI_PR_PR0               (1UL << 0)

#ifdef __cplusplus
}
#endif
