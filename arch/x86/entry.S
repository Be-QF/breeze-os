/* Breeze kernel entry stub.
 *
 * Stage 1 jumps here with a flat 32-bit address space.  We clear .bss, set up
 * a stack and hand control to C++.
 */
    .section .text.start, "ax"
    .code32
    .global _start
_start:
    cli
    cld

    /* zero the BSS */
    movl $__bss_start, %edi
    movl $__bss_end, %ecx
    subl %edi, %ecx
    jz 1f
    xorl %eax, %eax
    rep stosb
1:
    movl $0x90000, %esp
    movl $0, %ebp

    /* kmain(uint32_t e820_info) where 0x500 holds the count + entries */
    pushl $0x0500
    call kmain

2:
    cli
    hlt
    jmp 2b
