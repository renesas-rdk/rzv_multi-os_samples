/*
 * Exception handlers for debugging (override the weak handlers in startup.asm).
 * When an exception happens, the CPU stops in a loop. Read g_abort_info
 * in the debugger (Expressions view):
 *   - type : 1 = Data Abort, 2 = Prefetch Abort, 3 = Undefined instruction
 *   - pc   : address of the faulting instruction
 *   - dfar : data address accessed (Data Abort)   / ifar : instruction address (Prefetch Abort)
 *   - dfsr : data fault status                   / ifsr : instruction fault status
 *            (FS bits: 0x21 = alignment fault, 0x0C-0x0F = MPU permission,
 *             0x10 = synchronous external abort, 0x11 = async external abort)
 *   - spsr : CPU mode/state before the exception
 *   - lr_usr/sp_usr : LR/SP of the interrupted task (SYS mode)
 */
#include <stdint.h>

typedef struct
{
    uint32_t type;
    uint32_t pc;
    uint32_t spsr;
    uint32_t dfsr;
    uint32_t dfar;
    uint32_t ifsr;
    uint32_t ifar;
    uint32_t lr_usr;
    uint32_t sp_usr;
} abort_info_t;

volatile abort_info_t g_abort_info;

void Abort_Handler(void) __attribute__((naked));
void Prefetch_Handler(void) __attribute__((naked));
void Undefined_Handler(void) __attribute__((naked));

/* r0 = type, r1 = faulting PC; called in the exception mode (mode in r2) */
#define SAVE_FAULT_INFO(type, pc_adjust, mode)                                  \
    __asm volatile (                                                            \
        "ldr   r0, =g_abort_info              \n"                               \
        "mov   r1, #" #type "                 \n"                               \
        "str   r1, [r0, #0]                   \n"                               \
        "sub   r1, lr, #" #pc_adjust "        \n"                               \
        "str   r1, [r0, #4]                   \n"                               \
        "mrs   r1, spsr                       \n"                               \
        "str   r1, [r0, #8]                   \n"                               \
        "mrc   p15, 0, r1, c5, c0, 0          \n" /* DFSR */                    \
        "str   r1, [r0, #12]                  \n"                               \
        "mrc   p15, 0, r1, c6, c0, 0          \n" /* DFAR */                    \
        "str   r1, [r0, #16]                  \n"                               \
        "mrc   p15, 0, r1, c5, c0, 1          \n" /* IFSR */                    \
        "str   r1, [r0, #20]                  \n"                               \
        "mrc   p15, 0, r1, c6, c0, 2          \n" /* IFAR */                    \
        "str   r1, [r0, #24]                  \n"                               \
        "cps   #0x1F                          \n" /* SYS mode: task LR/SP */    \
        "mov   r1, lr                         \n"                               \
        "mov   r2, sp                         \n"                               \
        "cps   #" #mode "                     \n" /* back to exception mode */  \
        "str   r1, [r0, #28]                  \n"                               \
        "str   r2, [r0, #32]                  \n"                               \
        "1:    b 1b                           \n"                               \
        ::: "r0", "r1", "r2", "memory")

void Abort_Handler (void)
{
    SAVE_FAULT_INFO(1, 8, 0x17);       /* ABT mode, PC = lr - 8 */
}

void Prefetch_Handler (void)
{
    SAVE_FAULT_INFO(2, 4, 0x17);       /* ABT mode, PC = lr - 4 */
}

void Undefined_Handler (void)
{
    SAVE_FAULT_INFO(3, 4, 0x1B);       /* UND mode, PC = lr - 4 (ARM) / lr - 2 (Thumb) */
}
