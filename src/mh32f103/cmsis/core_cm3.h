/*
 * Minimal CMSIS Cortex-M3 definitions required by the supplied MH32F10x
 * peripheral library. Startup and interrupt vectors remain provided by
 * libopencm3.
 */

#ifndef MH32_CORE_CM3_COMPAT_H
#define MH32_CORE_CM3_COMPAT_H

#include <stdint.h>

#define __I volatile const
#define __O volatile
#define __IO volatile

#define __ASM __asm
#define __INLINE inline
#define __STATIC_INLINE static inline

#define __WFI() __asm volatile ("wfi")
#define __WFE() __asm volatile ("wfe")
#define __DSB() __asm volatile ("dsb 0xF" ::: "memory")

typedef struct {
    __I uint32_t CPUID;
    __IO uint32_t ICSR;
    __IO uint32_t VTOR;
    __IO uint32_t AIRCR;
    __IO uint32_t SCR;
    __IO uint32_t CCR;
    __IO uint8_t SHP[12];
    __IO uint32_t SHCSR;
    __IO uint32_t CFSR;
    __IO uint32_t HFSR;
    __IO uint32_t DFSR;
    __IO uint32_t MMFAR;
    __IO uint32_t BFAR;
    __IO uint32_t AFSR;
} SCB_Type;

#define SCB_BASE 0xE000ED00UL
#define SCB ((SCB_Type *)SCB_BASE)

#define SCB_AIRCR_VECTKEY_Pos 16U
#define SCB_AIRCR_VECTKEY_Msk (0xFFFFUL << SCB_AIRCR_VECTKEY_Pos)
#define SCB_AIRCR_SYSRESETREQ_Msk (1UL << 2U)

__STATIC_INLINE void NVIC_SystemReset(void)
{
    __DSB();
    SCB->AIRCR = (0x5FAUL << SCB_AIRCR_VECTKEY_Pos)
               | (SCB->AIRCR & (7UL << 8U))
               | SCB_AIRCR_SYSRESETREQ_Msk;
    __DSB();
    for (;;) {
        __ASM volatile ("nop");
    }
}

#endif
