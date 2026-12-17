/* Minimal dynamic Linux MIPS o32 entry for a C main without constructors.
 * Let the device's glibc initialize the process and handle exit. */
    .text
    .set noreorder
    .abicalls
    .globl __start
    .ent __start
__start:
    bal     1f
    nop
1:  .cpload $ra
    move    $ra, $zero
    lw      $a0, %got(main)($gp)
    lw      $a1, 0($sp)
    addiu   $a2, $sp, 4
    move    $a3, $zero             /* init */
    addiu   $sp, $sp, -32
    sw      $zero, 16($sp)         /* fini */
    sw      $v0, 20($sp)           /* rtld_fini from the dynamic loader */
    sw      $sp, 24($sp)           /* stack end */
    lw      $t9, %call16(__libc_start_main)($gp)
    jalr    $t9
    nop
    break
    .end __start

    /* glibc's startup objects normally export this marker. Without it this
     * libc selects the legacy FILE layout and crashes during stdio teardown. */
    .section .rodata
    .balign 4
    .globl _IO_stdin_used
    .type _IO_stdin_used,@object
_IO_stdin_used:
    .word 0x20001
    .size _IO_stdin_used,4
    .section .note.GNU-stack,"",@progbits
