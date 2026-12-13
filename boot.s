.section ".text.boot"
.global _start

_start:
    mrs x1, mpidr_el1
    and x1, x1, #3
    cbz x1, core_zero

sleep_loop:
    wfe
    b sleep_loop

core_zero:
    ldr x1, =_start
    mov sp, x1

    // Clear .bss section so global variables start at 0!
    ldr x1, =__bss_start
    ldr x2, =__bss_end
clear_bss:
    cmp x1, x2
    b.ge run_kernel
    str xzr, [x1], #8
    b clear_bss

run_kernel:
    bl kernel_main
    b sleep_loop
