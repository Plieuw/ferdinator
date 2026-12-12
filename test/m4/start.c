// Minimal Cortex-M4F start-up for the QEMU benchmark: FPU on, .bss cleared,
// constructors, semihosting I/O, main(), exit. Our own (not rdimon's crt0) so
// the stack never depends on what the emulator reports as heap/stack.
#include <stdint.h>
#include <stdlib.h>
extern uint32_t __StackTop, __bss_start__, __bss_end__;
extern void __libc_init_array(void);
extern void initialise_monitor_handles(void);
extern int main(void);
void Reset_Handler(void)
{
    *(volatile uint32_t*)0xE000ED88 |= 0xFu << 20; // CPACR: FPU on
    __asm volatile("dsb\n isb");
    for (uint32_t* p = &__bss_start__; p < &__bss_end__; p++)
        *p = 0;
    initialise_monitor_handles();
    __libc_init_array();
    exit(main());
}
static void Fault(void)
{
    exit(99); // semihosting exit instead of hanging
}
__attribute__((section(".vectors"), used)) void (*const vectors[16])(void) = {
    (void (*)(void))&__StackTop, Reset_Handler, Fault, Fault, Fault, Fault, Fault,
};
