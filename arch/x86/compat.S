/* Program context switching for the int 0x80 compatibility layer.
 * program_save() captures callee-saved registers plus the return stack;
 * program_exit_to() restores them and resumes the kernel caller. */
    .section .text
    .code32

    .global program_save
program_save:
    movl 4(%esp), %eax          /* argument: u32* buffer */
    leal 4(%esp), %ecx          /* esp after this function returns */
    movl %ecx, 0(%eax)
    movl %ebp, 4(%eax)
    movl %ebx, 8(%eax)
    movl %esi, 12(%eax)
    movl %edi, 16(%eax)
    movl (%esp), %ecx           /* return address */
    movl %ecx, 20(%eax)
    xorl %eax, %eax
    ret

    .global program_exit_to
program_exit_to:
    movl 4(%esp), %edx          /* argument: u32* buffer */
    movl 0(%edx), %esp
    movl 4(%edx), %ebp
    movl 8(%edx), %ebx
    movl 12(%edx), %esi
    movl 16(%edx), %edi
    movl $1, %eax               /* make program_save() "return" 1 */
    sti                         /* the longjmp abandons the interrupt gate */
    jmp *20(%edx)
