ENTRY(start64) /* PVH enters at start32, named by the note */
KBASE = 0xffffffffc0000000;
PHDRS { text PT_LOAD FLAGS(5); ro PT_LOAD FLAGS(4); data PT_LOAD FLAGS(6); note PT_NOTE FLAGS(4); }
SECTIONS
{
	. = KBASE + 0x100000;
	_text = .;
	.text : AT(ADDR(.text) - KBASE) { *(.text.boot) *(.text .text.*) } :text
	. = ALIGN(4096); _etext = .;
	.note : AT(ADDR(.note) - KBASE) { KEEP(*(.note.pvh)) } :ro :note
	.rodata : AT(ADDR(.rodata) - KBASE) { *(.rodata .rodata.*) } :ro
	. = ALIGN(4096); _edata_ro = .;
	.data : AT(ADDR(.data) - KBASE) { *(.data .data.*) } :data
	.bss : AT(ADDR(.bss) - KBASE) { *(.bss .bss.*) } :data
	. = ALIGN(4096); _end = .;
	/DISCARD/ : { *(.comment) *(.eh_frame) *(.note.GNU-stack) *(.llvm_addrsig) *(.blood_*) *(.stack_sizes) }
}
ASSERT(_end < KBASE + 0x200000, "kernel must fit the 4K-mapped first 2 MiB")
