/* Single-path x86_64 glue: PVH entry -> long mode -> kboot; trap/syscall save+restore; tiny port/MSR helpers.
 * No thread switch here: a switch is a trap-frame copy done in Blood (sched.blood). */
#define KBASE 0xffffffffc0000000    /* kernel image window */
#define RAM   0xffffffff80000000    /* the same first GiB again, handed to Blood as `mut ram: [u8]` */
#define PHYS(x) ((x) - KBASE)
#define TF_WORDS 22

	.section .note.pvh, "a", @note
	.long 4, 8, 18                  /* XEN_ELFNOTE_PHYS32_ENTRY */
	.asciz "Xen"
	.quad PHYS(start32)

	.code32
	.section .text.boot, "ax"
	.globl start32
start32:                                /* ebx = hvm_start_info */
	/* 4 tables, zeroed by the ELF loader (bss): pml4, pdpt, pd, pt0 */
	mov $PHYS(pt_pdpt) + 3, %eax
	mov %eax, PHYS(kpml4)
	mov %eax, PHYS(kpml4) + 511 * 8
	mov $PHYS(pt_pd) + 3, %eax
	mov %eax, PHYS(pt_pdpt)
	mov %eax, PHYS(pt_pdpt) + 510 * 8
	mov %eax, PHYS(pt_pdpt) + 511 * 8
	xor %ecx, %ecx                  /* 1 GiB of 2M pages, RW NX */
1:	mov %ecx, %eax
	shl $21, %eax
	or $0x83, %eax
	mov %eax, PHYS(pt_pd)(, %ecx, 8)
	movl $0x80000000, PHYS(pt_pd) + 4(, %ecx, 8)
	inc %ecx
	cmp $512, %ecx
	jne 1b
	movl $PHYS(pt_low) + 3, PHYS(pt_pd)     /* first 2M: 4K pages, W^X */
	movl $0, PHYS(pt_pd) + 4
	xor %ecx, %ecx
2:	mov %ecx, %eax
	shl $12, %eax
	mov $3, %esi                    /* data: RW NX */
	mov $0x80000000, %edx
	cmp $PHYS(_text), %eax
	jb 3f
	cmp $PHYS(_edata_ro), %eax
	jae 3f
	mov $1, %esi                    /* rodata: R NX */
	cmp $PHYS(_etext), %eax
	jae 3f
	xor %edx, %edx                  /* text: R X */
3:	or %esi, %eax
	mov %eax, PHYS(pt_low)(, %ecx, 8)
	mov %edx, PHYS(pt_low) + 4(, %ecx, 8)
	inc %ecx
	cmp $512, %ecx
	jne 2b
	mov $PHYS(kpml4), %eax
	mov %eax, %cr3
	mov %ebx, %ebp
	xor %ecx, %ecx
	mov $7, %eax
	cpuid
	and $1, %ebx                    /* FSGSBASE -> CR4 bit 16 */
	shl $16, %ebx
	or $0x620, %ebx                 /* PAE | OSFXSR | OSXMMEXCPT */
	mov %ebx, %cr4
	mov $0xc0000080, %ecx           /* EFER: SCE | LME | NXE */
	mov $0x901, %eax
	xor %edx, %edx
	wrmsr
	mov $0x80010023, %eax           /* PG | WP | NE | MP | PE */
	mov %eax, %cr0
	lgdt PHYS(gdtr32)
	ljmp $8, $PHYS(start64)

	.code64
start64:
	movabs $4f, %rax
	jmp *%rax
4:	lea kstack_top(%rip), %rsp
	lea gdt(%rip), %rdi
	mov %rdi, gdtr32 + 2(%rip)
	lgdt gdtr32(%rip)
	mov $0x10, %eax
	mov %eax, %ss
	xor %eax, %eax
	mov %eax, %ds
	mov %eax, %es
	mov %eax, %fs
	mov %eax, %gs
	lea tss(%rip), %rax             /* patch TSS base into the GDT */
	mov %ax, gdt + 0x28 + 2(%rip)
	shr $16, %rax
	mov %al, gdt + 0x28 + 4(%rip)
	mov %ah, gdt + 0x28 + 7(%rip)
	mov $0x28, %eax
	ltr %ax
	lea idt(%rip), %rdi             /* 32 exception gates */
	lea vectors(%rip), %rax
	mov $32, %ecx
5:	mov %ax, (%rdi)
	movw $8, 2(%rdi)
	movw $0x8e00, 4(%rdi)
	mov %rax, %rdx
	shr $16, %rdx
	mov %dx, 6(%rdi)
	movl $-1, 8(%rdi)
	add $16, %rdi
	add $16, %rax
	dec %ecx
	jnz 5b
	lidt idtr(%rip)
	mov $0xc0000081, %ecx           /* STAR, LSTAR, SFMASK */
	xor %eax, %eax
	mov $8, %edx
	wrmsr
	inc %ecx
	lea syscall_entry(%rip), %rax
	or $-1, %edx
	wrmsr
	add $2, %ecx
	mov $0x47700, %eax              /* clear TF IF DF NT AC in the kernel */
	xor %edx, %edx
	wrmsr
	lea kstate(%rip), %rdi          /* kboot(mut Kernel, mut ram, info, free_from, kroot) */
	mov $RAM, %rsi
	mov $1 << 30, %edx
	mov %ebp, %ecx
	mov $PHYS(_end), %r8d
	mov $PHYS(kpml4), %r9d
	call kboot

/* Every return to user mode: pop kstate.tf, iretq. */
trap_return:
	lea kstate(%rip), %rsp
	pop %r15
	pop %r14
	pop %r13
	pop %r12
	pop %rbp
	pop %rbx
	pop %r11
	pop %r10
	pop %r9
	pop %r8
	pop %rdi
	pop %rsi
	pop %rdx
	pop %rcx
	pop %rax
	add $16, %rsp
	iretq

syscall_entry:                          /* rcx = rip, r11 = rflags */
	mov %rsp, kstate + 20 * 8(%rip)
	lea kstate + 20 * 8(%rip), %rsp
	push %r11
	push $0x23
	push %rcx
	push $0
	push $0x80
	jmp trap_common

	.balign 16
vectors:                                /* user traps land on TSS.rsp0 = end of kstate.tf */
	.set n, 0
	.rept 32
	.balign 16
	.if !((n == 8) || (n >= 10 && n <= 14) || (n == 17) || (n == 21) || (n == 29) || (n == 30))
	push $0
	.endif
	push $n
	jmp trap_common
	.set n, n + 1
	.endr
	.balign 16

trap_common:
	push %rax
	push %rcx
	push %rdx
	push %rsi
	push %rdi
	push %r8
	push %r9
	push %r10
	push %r11
	push %rbx
	push %rbp
	push %r12
	push %r13
	push %r14
	push %r15
	testb $3, 18 * 8(%rsp)          /* trap from kernel mode is fatal */
	jz 1f
	lea kstack_top(%rip), %rsp
	lea kstate(%rip), %rdi
	mov $RAM, %rsi
	mov $1 << 30, %edx
	call ktrap
	jmp trap_return
1:	mov 15 * 8(%rsp), %edi
	mov 17 * 8(%rsp), %rsi
	call kpanic

/* All __blood_trap_* symbols resolve here (build.sh --defsym): report the trapping PC. */
	.globl blood_trap
blood_trap:
	mov $0xb1, %edi
	pop %rsi
	push %rsi
	call kpanic

	.section .text.hw, "ax"
	.macro fn name
	.globl \name
\name:
	.endm
fn hw_putc
	mov $0x3fd, %edx
1:	in %dx, %al
	test $0x20, %al
	jz 1b
	mov $0xf8, %dl
	mov %edi, %eax
	out %al, %dx
	ret
fn hw_getc                              /* -1 when no byte is waiting */
	mov $0x3fd, %edx
	in %dx, %al
	test $1, %al
	jz 1f
	mov $0xf8, %dl
	in %dx, %al
	movzbl %al, %eax
	ret
1:	or $-1, %eax
	ret
fn hw_exit                              /* isa-debug-exit: status = code << 1 | 1 */
	mov %edi, %eax
	out %al, $0xf4
1:	hlt
	jmp 1b
fn hw_cr3
	mov %rdi, %cr3
	ret
fn hw_set_fsbase
	mov %edi, %eax
	mov %rdi, %rdx
	shr $32, %rdx
	mov $0xc0000100, %ecx
	wrmsr
	ret
fn hw_fsbase
	mov $0xc0000100, %ecx
	rdmsr
	shl $32, %rdx
	or %rdx, %rax
	ret
fn hw_fpu_save
	fxsave64 (%rdi)
	ret
fn hw_fpu_load
	fxrstor64 (%rdi)
	ret
fn hw_cr2
	mov %cr2, %rax
	ret
fn hw_idle
	pause
	ret
fn hw_tsc
	rdtsc
	shl $32, %rdx
	or %rdx, %rax
	ret
/* compiler-emitted libcalls */
fn memcpy
fn memmove
	mov %rdi, %rax
	mov %rdx, %rcx
	mov %rdi, %rdx
	sub %rsi, %rdx
	cmp %rcx, %rdx
	jb 1f
	rep movsb
	ret
1:	lea -1(%rdi, %rcx), %rdi
	lea -1(%rsi, %rcx), %rsi
	std
	rep movsb
	cld
	ret
fn memset
	mov %rdi, %r8
	mov %esi, %eax
	mov %rdx, %rcx
	rep stosb
	mov %r8, %rax
	ret
fn memcmp
fn bcmp
	mov %rdx, %rcx
	xor %eax, %eax
	cmp %eax, %eax
	repe cmpsb
	setne %al
	ret

	.data
	.balign 8
gdt:	.quad 0, 0x00209a0000000000, 0x0000920000000000 /* null, kcode 0x08, kdata 0x10 */
	.quad 0x0000f20000000000, 0x0020fa0000000000    /* udata 0x1b, ucode 0x23 */
	.quad 0x0000890000000067, 0xffffffff            /* tss 0x28 */
gdtr32:	.word . - gdt - 1
	.quad PHYS(gdt)
idtr:	.word 32 * 16 - 1
	.quad idt
	.balign 8
tss:	.long 0
	.quad kstate + TF_WORDS * 8     /* rsp0 */
	.skip 104 - 12 - 2
	.word 104

	.bss
	.balign 4096
	.globl kpml4
kpml4:	.skip 4096
pt_pdpt: .skip 4096
pt_pd:	.skip 4096
pt_low:	.skip 4096
idt:	.skip 32 * 16
	.skip 32768
kstack_top:
	.balign 64
	.globl kstate
kstate:	.skip 0x28000                   /* >= size_of<Kernel>, checked by a host test */
