/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef SYSTEM_ARCH_PPC64LE_ASM_DEFS_H
#define SYSTEM_ARCH_PPC64LE_ASM_DEFS_H


#define SYMBOL(name)			.global name; name
#define SYMBOL_END(name)		1: .size name, 1b - name
#define STATIC_FUNCTION(name)	.type name, @function; name
#define FUNCTION(name)			.global name; .type name, @function; name
#define FUNCTION_END(name)		1: .size name, 1b - name

// Switches to the endianness the code was assembled for when it is executed
// in the other one: the first word is a trap that is never taken in our
// endianness and "b .+8" in the other, where it leads into the byte swapped
// instructions that flip MSR[LE] and return past them. Clobbers r10, r11, lr,
// srr0 and srr1.
#define FIXUP_ENDIAN \
	tdi	0, 0, 0x48; \
	b	191f; \
	.long	0xa600607d;	/* mfmsr r11 */ \
	.long	0x01006b69;	/* xori r11, r11, 1 */ \
	.long	0x00004039;	/* li r10, 0 */ \
	.long	0x6401417d;	/* mtmsrd r10, 1 */ \
	.long	0x05009f42;	/* bcl 20, 31, $+4 */ \
	.long	0xa602487d;	/* mflr r10 */ \
	.long	0x14004a39;	/* addi r10, r10, 20 */ \
	.long	0xa6035a7d;	/* mtsrr0 r10 */ \
	.long	0xa6037b7d;	/* mtsrr1 r11 */ \
	.long	0x2400004c;	/* rfid */ \
191:


#endif	/* SYSTEM_ARCH_PPC64LE_ASM_DEFS_H */
