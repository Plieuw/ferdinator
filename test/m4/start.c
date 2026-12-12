// Minimal Cortex-M4F start-up for the QEMU benchmark (semihosting crt0 does the rest).
#include <stdint.h>
extern void _start(void);
extern uint32_t __StackTop;
void Reset_Handler(void)
{
    *(volatile uint32_t*)0xE000ED88 |= 0xFu << 20; // CPACR: FPU on
    __asm volatile("dsb\n isb");
    _start();
    for (;;) {}
}
static void Fault(void) { for (;;) {} }
__attribute__((section(".vectors"), used)) void (*const vectors[16])(void) = {
    (void (*)(void))&__StackTop, Reset_Handler, Fault, Fault, Fault, Fault, Fault,
};
