/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


/**	This file contains the first part of the ".init" and ".fini" sections in
 *	the ELF executable.
 *	The functions defined here will be called during initialization/termination
 *	of the loaded executable/library. The ".init" and ".fini" sections are
 *	stacked together like this:
 *
 *	crti.S		entry point
 *				call to _init_before/_term_before
 *	crtbegin.S	GCC specific: constructors/destructors are called, ...
 *	crtend.S
 *	crtn.S		call to _init_after/_term_after
 *				exit
 */

#define FUNCTION(x) .global x; .type x, @function; x


	.abiversion 2

	.section .init

FUNCTION(_init):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	_init, . - _init

	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -32(%r1)
	// crtbegin.o stuff comes here


	.section .fini

FUNCTION(_fini):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	_fini, . - _fini

	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -32(%r1)
	// crtend.o stuff comes here
