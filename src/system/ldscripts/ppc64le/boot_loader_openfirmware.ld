OUTPUT_FORMAT("elf64-powerpcle")
OUTPUT_ARCH(powerpc:common64)

ENTRY(_start)

SECTIONS
{
	/* SLOF byte swaps the headers of little endian files in place, and it
	   swaps one program header more than there are. Keep our code out of
	   its way. */
	. = 0x2000000 + 0x1000;

	__text_begin = .;

	/* text/read-only data */
	.text :	{ *(.text.start)
	          *(.text .text.* .gnu.linkonce.t.*)
	          *(.sfpr .glink)
	          *(.rodata .rodata.* .gnu.linkonce.r.*) }

	__text_end = .;

	/* writable data  */
	. = ALIGN(0x10000);

	__data_begin = .;

	.data : {
		__ctor_list = .;
		*(.init_array .ctors)
		__ctor_end = .;

		__data_start = .;
		*(.data .data.* .gnu.linkonce.d.*)
		*(.data.rel.ro.local .data.rel.ro*)
		*(.toc1 .branch_lt)
		. = ALIGN(256);
		*(.got .toc)
	}

	/* uninitialized data (in same segment as writable data) */
	__bss_start = .;
	.bss : { *(.sbss .sbss.* .gnu.linkonce.sb.*)
		*(.bss .bss.* .gnu.linkonce.b.*)
		*(COMMON)
		. = ALIGN(0x1000);
	}

	_end = . ;

	/* The boot loader's own stack. It is not part of the bss, since that
	   gets cleared while we are already running on it. */
	.stack (NOLOAD) : {
		. += 0x40000;
		__stack_top = .;
	}

	/* Strip unnecessary stuff */
	/DISCARD/ : { *(.comment .note .note.* .eh_frame .dtors .debug_*
		.gnu.attributes) }
}
