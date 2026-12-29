/* x86_64 glue: two boot entries -> one page-table builder -> kboot; trap/syscall save+restore; tiny hardware helpers.
 * No thread switch here: a switch is a trap-frame copy done in Blood (proc.blood).
 *
 * Virtual layout, shared by every process above the user half:
 *   DMAP  all physical RAM, 2 MiB pages, RW NX. Handed to Blood as `mut ram: [u8]` (index = physical address)
 *   MMIO  device registers, uncached, mapped on demand by mmio_map
 *   KBASE the kernel image, 4 KiB pages, W^X */
#define KBASE 0xffffffffc0000000
#define DMAP  0xffff800000000000
#define MMIO  0xffffc00000000000
#define PHYS(x) ((x) - KBASE)       /* where QEMU's PVH loader puts it; Limine may load elsewhere: r12 = shift */
#define TF_WORDS 22
#define IRQ0 32                     /* vectors 32..47: timer, MSI, ..., 47 spurious */
#define NVEC 48

	.section .note.pvh, "a", @note
	.long 4, 8, 18                  /* XEN_ELFNOTE_PHYS32_ENTRY */
	.asciz "Xen"
	.quad PHYS(start32)

	.code32
	.section .text.boot, "ax"
	.globl start32
start32:                                /* PVH: ebx = hvm_start_info */
	cld
	mov $PHYS(_end), %esi           /* throw-away tables after the kernel: identity and KBASE -> first 1 GiB */
	mov %esi, %edi
	xor %eax, %eax
	mov $2048, %ecx
	rep stosl
	lea 0x1003(%esi), %eax
	mov %eax, (%esi)
	mov %eax, 511 * 8(%esi)
	lea 0x2003(%esi), %eax
	mov %eax, 0x1000(%esi)
	mov %eax, 0x1000 + 511 * 8(%esi)
	mov $0x83, %eax
1:	mov %eax, (%edi)
	movl $0, 4(%edi)
	add $8, %edi
	add $0x200000, %eax
	cmp $0x40000083, %eax
	jne 1b
	mov %esi, %cr3
	mov $0x20, %eax                 /* PAE */
	mov %eax, %cr4
	mov $0xc0000080, %ecx           /* EFER: LME | NXE */
	mov $0x900, %eax
	xor %edx, %edx
	wrmsr
	mov $0x80010023, %eax           /* PG | WP | NE | MP | PE */
	mov %eax, %cr0
	lgdt PHYS(gdtr32)
	ljmp $8, $PHYS(1f)

	.code64
1:	mov %ebx, %r13d
	xor %r12d, %r12d
	movabs $common, %rax
	jmp *%rax

	.globl start64
start64:                                /* Limine protocol: long mode, our image mapped at KBASE */
	cli
	cld
	mov req_addr + 40(%rip), %rax   /* executable address response */
	mov 8(%rax), %r12               /* physical base - virtual base + KBASE */
	sub 16(%rax), %r12
	add $KBASE, %r12
	lea requests - KBASE(%r12), %r13

common:	lea kstack_top(%rip), %rsp
	/* kpml4: [256] DMAP, [384] MMIO, [511] KBASE */
	.macro link sym, to, slot
	lea \sym - KBASE + 3(%r12), %rax
	mov %rax, \to + (\slot) * 8(%rip)
	.endm
	link pdpt_dmap, kpml4, 256
	link pdpt_mmio, kpml4, 384
	link pdpt_k, kpml4, 511
	link pd_k, pdpt_k, 511
	link pt_k, pd_k, 0
	link pd_dmap, pdpt_dmap, 0
	link pd_dmap + 4096, pdpt_dmap, 1
	link pd_dmap + 8192, pdpt_dmap, 2
	link pd_dmap + 12288, pdpt_dmap, 3
	mov $1, %r8d
	shl $63, %r8                    /* NX */
	lea 0x83(%r8), %rax             /* the first 4 GiB */
	lea pd_dmap(%rip), %rdi
	mov $2048, %ecx
1:	stosq
	add $0x200000, %rax
	loop 1b
	mov $512 << 30, %r14            /* with 1 GiB pages, all the rest too until map_high() knows the memory map */
	mov $0x80000001, %eax
	cpuid
	bt $26, %edx
	jnc 2f
	mov $4 << 30, %rax
	lea 0x83(%rax, %r8), %rax
	lea pdpt_dmap + 32(%rip), %rdi
	mov $508, %ecx
1:	stosq
	add $1 << 30, %rax
	loop 1b
2:	lea _text(%rip), %rsi           /* the image: text R-X, rodata R--, data RW- */
	lea _end(%rip), %r9
	lea _etext(%rip), %r10
	lea _edata_ro(%rip), %r11
	lea pt_k + 0x100 * 8(%rip), %rdi
1:	lea 1 - KBASE(%rsi, %r12), %rax
	cmp %r10, %rsi
	jb 3f
	or %r8, %rax
	cmp %r11, %rsi
	jb 3f
	or $2, %rax
3:	stosq
	add $4096, %rsi
	cmp %r9, %rsi
	jb 1b
	mov $0xc0000080, %ecx           /* EFER: SCE | LME | NXE */
	mov $0x901, %eax
	xor %edx, %edx
	wrmsr
	lea kpml4 - KBASE(%r12), %rax
	mov %rax, %cr3
	mov $0x80010023, %eax
	mov %rax, %cr0
	xor %ecx, %ecx
	mov $7, %eax
	cpuid
	mov $0x620, %eax                /* CR4: PAE | OSFXSR | OSXMMEXCPT, and when present: */
	.macro feat reg, bit, cr
	bt $\bit, \reg
	jnc 1f
	or $1 << \cr, %eax
1:
	.endm
	feat %ebx, 0, 16                /* FSGSBASE */
	feat %ebx, 7, 20                /* SMEP */
	feat %ebx, 20, 21               /* SMAP: user memory is only ever reached through DMAP */
	feat %ecx, 2, 11                /* UMIP */
	mov %rax, %cr4
	lea gdt(%rip), %rdi
	mov %rdi, gdtr32 + 2(%rip)
	lgdt gdtr32(%rip)
	pushq $8
	lea 1f(%rip), %rax
	push %rax
	lretq
1:	mov $0x10, %eax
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
	lea idt(%rip), %rdi
	lea vectors(%rip), %rax
	mov $NVEC, %ecx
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
	movb $1, idt + 8 * 16 + 4(%rip) /* double fault runs on its own stack */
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
	lea kpml4 - KBASE(%r12), %rax   /* kboot(mut Kernel, mut ram, info, koff, kend, kroot) -> length of `ram` */
	push %rax
	push %rax
	lea kstate(%rip), %rdi
	movabs $DMAP, %rsi
	mov %r14, %rdx
	mov %r13, %rcx
	mov %r12, %r8
	lea _end - KBASE(%r12), %r9
	call kboot
	mov %rax, ramlen(%rip)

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
	.rept NVEC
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
	testb $3, 18 * 8(%rsp)          /* trap from kernel mode is fatal... */
	jz 1f
	lea kstack_top(%rip), %rsp
	lea kstate(%rip), %rdi
	movabs $DMAP, %rsi
	mov ramlen(%rip), %rdx
	call ktrap
	jmp trap_return
1:	cmpl $IRQ0, 15 * 8(%rsp)        /* ... unless it is an interrupt ending hw_idle */
	jb 2f
	andb $~2, 19 * 8 + 1(%rsp)      /* return with IF clear */
	mov 15 * 8(%rsp), %rax
	mov %rax, 14 * 8(%rsp)          /* rax = vector */
	add $11 * 8, %rsp
	pop %rsi
	pop %rdx
	pop %rcx
	pop %rax
	add $16, %rsp
	iretq
2:	mov 15 * 8(%rsp), %ecx
	mov 17 * 8(%rsp), %r8
	jmp panic

/* All __blood_trap_* symbols resolve here (build.sh --defsym): report the trapping PC. */
	.globl blood_trap
blood_trap:
	mov $0xb1, %ecx
	mov (%rsp), %r8
panic:	lea kstate(%rip), %rdi
	movabs $DMAP, %rsi
	mov ramlen(%rip), %rdx
	and $-16, %rsp
	call kpanic

	.section .text.hw, "ax"
	.macro fn name
	.globl \name
\name:
	.endm
fn hw_in                                /* (port, bytes) */
	mov %edi, %edx
	xor %eax, %eax
	cmp $2, %esi
	jb 1f
	je 2f
	in %dx, %eax
	ret
1:	in %dx, %al
	ret
2:	in %dx, %ax
	ret
fn hw_out                               /* (port, bytes, value) */
	mov %edx, %eax
	mov %edi, %edx
	cmp $2, %esi
	jb 1f
	je 2f
	out %eax, %dx
	ret
1:	out %al, %dx
	ret
2:	out %ax, %dx
	ret
fn hw_mmio_r                            /* (offset in the MMIO window, bytes) */
	movabs $MMIO, %rdx
	add %rdx, %rdi
	xor %eax, %eax
	cmp $2, %esi
	jb 1f
	je 2f
	cmp $4, %esi
	ja 8f
	mov (%rdi), %eax
	ret
1:	movb (%rdi), %al
	ret
2:	movw (%rdi), %ax
	ret
8:	mov (%rdi), %rax
	ret
fn hw_mmio_w                            /* (offset, bytes, value) */
	movabs $MMIO, %rax
	add %rax, %rdi
	cmp $2, %esi
	jb 1f
	je 2f
	cmp $4, %esi
	ja 8f
	mov %edx, (%rdi)
	ret
1:	mov %dl, (%rdi)
	ret
2:	mov %dx, (%rdi)
	ret
8:	mov %rdx, (%rdi)
	ret
fn hw_rdmsr
	mov %edi, %ecx
	rdmsr
	shl $32, %rdx
	or %rdx, %rax
	ret
fn hw_wrmsr
	mov %edi, %ecx
	mov %esi, %eax
	mov %rsi, %rdx
	shr $32, %rdx
	wrmsr
	ret
fn hw_cpuid                             /* (leaf, word): eax ebx ecx edx of subleaf 0 */
	push %rbx
	mov %edi, %eax
	xor %ecx, %ecx
	cpuid
	cmp $2, %esi
	cmove %ecx, %eax
	cmova %edx, %eax
	cmp $1, %esi
	cmove %ebx, %eax
	pop %rbx
	ret
fn hw_sync                              /* compiler barrier: devices may have read or written `ram` */
	ret
fn hw_halt
	cli
1:	hlt
	jmp 1b
fn hw_cr3
	mov %rdi, %cr3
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
fn hw_idle                              /* sleep until an interrupt; returns its vector */
	sti
	hlt
	ret
fn hw_log
	mov logw(%rip), %eax
	mov %eax, %ecx
	and $4095, %ecx
	lea klog(%rip), %rdx
	mov %dil, (%rdx, %rcx)
	inc %eax
	mov %eax, logw(%rip)
	ret
fn hw_logged
	mov logr(%rip), %ecx
	mov logw(%rip), %edx
	mov %edx, %eax
	sub %ecx, %eax
	jz 1f
	cmp $4096, %eax
	jbe 2f
	lea -4096(%rdx), %ecx           /* the oldest bytes are gone */
2:	lea 1(%rcx), %eax
	mov %eax, logr(%rip)
	and $4095, %ecx
	lea klog(%rip), %rdx
	movzbl (%rdx, %rcx), %eax
	ret
1:	mov $256, %eax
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
idtr:	.word NVEC * 16 - 1
	.quad idt
	.balign 8
tss:	.long 0
	.quad kstate + TF_WORDS * 8     /* rsp0 */
	.skip 24
	.quad idt + NVEC * 16 + 1024    /* ist1 */
	.skip 104 - 12 - 24 - 8 - 2
	.word 104
	.balign 8                       /* Limine boot protocol, base revision 3; boot.blood reads the responses */
	.globl limine_base
limine_base: .quad 0xf9562b2d5c95a6c8, 0x6a7b384944536bdc, 3
	.macro request a, b
	.quad 0xc7b1dd30df4c8b88, 0x0a82e883a194f07b, \a, \b, 0, 0
	.endm
requests:
	request 0x48dcf1cb8ad2b852, 0x63984e959a98244b  /* higher-half direct map */
	request 0x67cf3d9d378a806f, 0xe304acdfc50c3c62  /* memory map */
	request 0x9d5827dcd881dd75, 0xa3148604f6fab11b  /* framebuffer */
	request 0x3e7e279702be32af, 0xca1c4f3bd1280cee  /* modules */
	request 0xc5e77b6b397e7b43, 0x27637845accdcf3c  /* ACPI RSDP */
	request 0x4b161536e598651e, 0xb390ad4a2f1f303a  /* command line */
	request 0x502746e184c088aa, 0xfbc5ec83e6327893  /* date at boot */
req_addr:
	request 0x71ba76863cc55f63, 0xb2644a48c516a487  /* executable address */

	.bss
	.balign 4096
kpml4:	.skip 4096
pdpt_k:	.skip 4096
pd_k:	.skip 4096
pt_k:	.skip 4096
pdpt_mmio: .skip 4096
pdpt_dmap: .skip 4096
pd_dmap: .skip 4 * 4096
idt:	.skip NVEC * 16
	.skip 1024                      /* double-fault stack */
	.skip 32768
	.balign 64
kstack_top:
ramlen:	.quad 0
	.balign 64
klog:	.skip 4096
logw:	.skip 4
logr:	.skip 4
	.balign 64
	.globl kstate
kstate:	.skip 0x50000                   /* >= size_of<Kernel>, checked by a host test */
