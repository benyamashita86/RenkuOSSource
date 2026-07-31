/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _SYSTEM_ARCH_PPC64LE_ELF_H
#define _SYSTEM_ARCH_PPC64LE_ELF_H


// relocation types

#define R_PPC64_NONE			0
#define R_PPC64_ADDR32			1
#define R_PPC64_ADDR24			2
#define R_PPC64_ADDR16			3
#define R_PPC64_ADDR16_LO		4
#define R_PPC64_ADDR16_HI		5
#define R_PPC64_ADDR16_HA		6
#define R_PPC64_ADDR14			7
#define R_PPC64_REL24			10
#define R_PPC64_REL14			11
#define R_PPC64_COPY			19
#define R_PPC64_GLOB_DAT		20
#define R_PPC64_JMP_SLOT		21
#define R_PPC64_RELATIVE		22
#define R_PPC64_UADDR32			24
#define R_PPC64_UADDR16			25
#define R_PPC64_REL32			26
#define R_PPC64_ADDR64			38
#define R_PPC64_ADDR16_HIGHER	39
#define R_PPC64_ADDR16_HIGHERA	40
#define R_PPC64_ADDR16_HIGHEST	41
#define R_PPC64_ADDR16_HIGHESTA	42
#define R_PPC64_UADDR64			43
#define R_PPC64_REL64			44
#define R_PPC64_TOC16			47
#define R_PPC64_TOC16_LO		48
#define R_PPC64_TOC16_HI		49
#define R_PPC64_TOC16_HA		50
#define R_PPC64_TOC				51
#define R_PPC64_ADDR16_DS		56
#define R_PPC64_ADDR16_LO_DS	57
#define R_PPC64_TOC16_DS		63
#define R_PPC64_TOC16_LO_DS		64
#define R_PPC64_TLS				67
#define R_PPC64_DTPMOD64		68
#define R_PPC64_TPREL16			69
#define R_PPC64_TPREL16_LO		70
#define R_PPC64_TPREL16_HI		71
#define R_PPC64_TPREL16_HA		72
#define R_PPC64_TPREL64			73
#define R_PPC64_DTPREL16		74
#define R_PPC64_DTPREL16_LO		75
#define R_PPC64_DTPREL16_HI		76
#define R_PPC64_DTPREL16_HA		77
#define R_PPC64_DTPREL64		78
#define R_PPC64_TLSGD			107
#define R_PPC64_TLSLD			108
#define R_PPC64_ADDR16_HIGH		110
#define R_PPC64_ADDR16_HIGHA	111
#define R_PPC64_REL16			249
#define R_PPC64_REL16_LO		250
#define R_PPC64_REL16_HI		251
#define R_PPC64_REL16_HA		252

// e_flags: the ABI version lives in the two low bits
#define EF_PPC64_ABI				3

// dynamic section entries
#define DT_PPC64_GLINK				0x70000000
#define DT_PPC64_OPT				0x70000003

// st_other: the local entry point offset is encoded in the three high bits
#define STO_PPC64_LOCAL_BIT			5
#define STO_PPC64_LOCAL_MASK		(7 << STO_PPC64_LOCAL_BIT)

// The thread pointer (r13) points 0x7000 past the start of the TLS block, and
// the DTV entries are biased by 0x8000.
#define TLS_TP_OFFSET				0x7000
#define TLS_DTV_OFFSET				0x8000


#endif	/* _SYSTEM_ARCH_PPC64LE_ELF_H */
