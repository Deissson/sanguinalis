/* Process entry: %rdi (and %rsp + 8) point at argc, argv[], NULL, envp[], NULL. */
	.globl	_start
	.type	_start, @function
_start:
	xor	%ebp, %ebp
	mov	%rdi, %rbx
	and	$-16, %rsp
	mov	(%rbx), %edi
	lea	8(%rbx), %rsi
	lea	16(%rbx, %rdi, 8), %rdx
	mov	%rdx, environ(%rip)
	call	main
	mov	%eax, %edi
	call	exit
	.bss
	.globl	environ, errno
environ:	.quad 0
errno:	.long 0
	.section .note.GNU-stack, "", @progbits
