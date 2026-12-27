#ifndef LAB6_C_MMU_H
#define LAB6_C_MMU_H

#ifndef __ASSEMBLER__
#include "types.h"

/**
 * Build the initial kernel mappings and configure EL1 translation registers.
 *
 * Map the first 1 GiB using 2 MiB blocks, with normal memory below
 * PA_DEVICE_BASE and device memory at or above it. Install the same PGD in
 * TTBR0_EL1 and TTBR1_EL1 for identity and high linear mappings, respectively.
 * Configure TCR_EL1 and MAIR_EL1 without enabling the MMU.
 *
 * Call at EL1 with the MMU disabled. All three tables must already be zeroed
 * and aligned to 4 KiB; their physical addresses are accessed directly.
 *
 * @param pa_kernel_pgd    Physical address of the zeroed PGD table.
 * @param pa_kernel_pud    Physical address of the zeroed PUD table.
 * @param pa_kernel_pmd    Physical address of the zeroed PMD table.
 */
void init_kernel_tables(uintptr_t pa_kernel_pgd, uintptr_t pa_kernel_pud, uintptr_t pa_kernel_pmd);

/** Install the physical address of the user PGD in TTBR0_EL1 and invalidate stale translations. */
void mmu_install_user_root(uintptr_t pgd_pa);

/**
 * Write an L0 (PGD) descriptor pointing to an L1 (PUD) table.
 *
 * @param table_addr       Writable CPU-accessible address of the PGD, aligned to 4 KiB.
 * @param pa_target        Physical address of the PUD, aligned to 4 KiB.
 * @param addr             Virtual address whose bits [47:39] select the PGD entry.
 * @param descriptor_flags L0 table type (0b11) and any valid table attributes,
 *                         excluding the target address bits.
 * @return The installed descriptor: pa_target | descriptor_flags.
 */
uint64_t map_pgd_entry(uintptr_t table_addr,
                       uintptr_t pa_target,
                       uintptr_t addr,
                       uint64_t descriptor_flags);

/**
 * Write an L1 (PUD) descriptor for an L2 (PMD) table or a 1 GiB block.
 *
 * @param table_addr       Writable CPU-accessible address of the PUD, aligned to 4 KiB.
 * @param pa_target        Physical address of the PMD (4 KiB aligned) or the start of
 *                         the mapped block (1 GiB aligned).
 * @param addr             Virtual address whose bits [38:30] select the PUD entry.
 * @param descriptor_flags L1 table type (0b11) or block type (0b01), with the
 *                         corresponding attributes and no target address bits.
 * @return The installed descriptor: pa_target | descriptor_flags.
 */
uint64_t map_pud_entry(uintptr_t table_addr,
                       uintptr_t pa_target,
                       uintptr_t addr,
                       uint64_t descriptor_flags);

/**
 * Write an L2 (PMD) descriptor for an L3 page table or a 2 MiB block.
 *
 * @param table_addr       Writable CPU-accessible address of the PMD, aligned to 4 KiB.
 * @param pa_target        Physical address of the L3 table (4 KiB aligned) or the start
 *                         of the mapped block (2 MiB aligned).
 * @param addr             Virtual address whose bits [29:21] select the PMD entry.
 * @param descriptor_flags L2 table type (0b11) or block type (0b01), with the
 *                         corresponding attributes and no target address bits.
 * @return The installed descriptor: pa_target | descriptor_flags.
 */
uint64_t map_pmd_entry(uintptr_t table_addr,
                       uintptr_t pa_target,
                       uintptr_t addr,
                       uint64_t descriptor_flags);

/**
 * Write an L3 page descriptor mapping one 4 KiB page.
 *
 * @param table_addr       Writable CPU-accessible address of the L3 table, aligned to 4 KiB.
 * @param pa_target        Physical address of the mapped page, aligned to 4 KiB.
 * @param addr             Virtual address whose bits [20:12] select the page table entry.
 * @param descriptor_flags L3 page type (0b11) and valid page attributes,
 *                         excluding the target address bits.
 * @return The installed descriptor: pa_target | descriptor_flags.
 */
uint64_t map_pte_entry(uintptr_t table_addr,
                       uintptr_t pa_target,
                       uintptr_t addr,
                       uint64_t descriptor_flags);

#endif

#endif
