/*
 * Start code for "camera-dynamic" builds (Makefile: DYNAMIC=1): programs linked against the camera's own
 * glibc 2.13 and EFL 1.7.99 (build/sysroot), with our start code instead of Debian's crt files, which
 * need GLIBC_2.34. Same call as glibc's crt1.o: __libc_start_main(main, argc, argv, init, fini, rtld_fini, stack_end).
 * The stack is kept 8-byte aligned at that call: with a 4-byte offset every double passed on the stack is read
 * wrong (printf("%.1f") prints 0.0).
 */
	.arm
	.global _start
	.section .note.GNU-stack,"",%progbits
	.text
_start:
	mov	fp, #0			@ bottom of the frame chain
	mov	lr, #0
	pop	{r1}			@ argc
	mov	r2, sp			@ argv
	and	sp, sp, #-8		@ 8-byte aligned from here on
	mov	r0, #0
	push	{r0}			@ [sp+12] pad: four pushes keep sp aligned
	push	{r2}			@ [sp+8]  stack_end
	push	{r0}			@ [sp+4]  rtld_fini (none)
	push	{r0}			@ [sp]    fini (none)
	ldr	r0, =main
	mov	r3, #0			@ init (none: no constructors)
	bl	__libc_start_main
1:	b	1b
