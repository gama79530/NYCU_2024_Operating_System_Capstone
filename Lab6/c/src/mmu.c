#include "mmu.h"
#include "arm_v8.h"
#include "config.h"
#include "peripheral.h"
#include "util.h"

/***** Private constants *****/

#define DEFINE_MAP_ENTRY(name, shift)                                        \
    uint64_t name(uintptr_t table_addr, uintptr_t pa_target, uintptr_t addr, \
                  uint64_t descriptor_flags)                                 \
    {                                                                        \
        uint16_t index = (addr >> (shift)) & PT_INDEX_MASK;                  \
        uint64_t descriptor = pa_target | descriptor_flags;                  \
        ((uint64_t *) table_addr)[index] = descriptor;                       \
        return descriptor;                                                   \
    }

#define MMU_NORMAL_BLOCK_FLAGS \
    (DESCRIPTOR_BLOCK | (MAIR_EL1_NORMAL_NC_IDX << 2) | DESCRIPTOR_ACCESS_FLAG)
#define MMU_DEVICE_BLOCK_FLAGS \
    (DESCRIPTOR_BLOCK | (MAIR_EL1_DEVICE_nGnRnE_IDX << 2) | DESCRIPTOR_ACCESS_FLAG)
#define MMU_USER_PAGE_FLAGS                                                           \
    (DESCRIPTOR_PAGE | (MAIR_EL1_NORMAL_NC_IDX << 2) | DESCRIPTOR_ACCESS_PERMISSION | \
     DESCRIPTOR_ACCESS_FLAG)

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

void init_kernel_tables(uintptr_t pa_kernel_pgd, uintptr_t pa_kernel_pud, uintptr_t pa_kernel_pmd)
{
    // PGD: install a descriptor pointing to the PUD. (512 GiB)
    map_pgd_entry(pa_kernel_pgd, pa_kernel_pud, KERNEL_LINEAR_BASE, DESCRIPTOR_TABLE);

    // PUD: install a descriptor pointing to the PMD. (1 GiB)
    map_pud_entry(pa_kernel_pud, pa_kernel_pmd, KERNEL_LINEAR_BASE, DESCRIPTOR_TABLE);

    /* PMD: map normal memory using 2 MiB blocks, total 512 entries. */
    uintptr_t pa_target = 0;
    uintptr_t addr = KERNEL_LINEAR_BASE;
    for (int i = 0; i < 512; i++) {
        uint64_t descriptor_flags =
            pa_target < PA_DEVICE_BASE ? MMU_NORMAL_BLOCK_FLAGS : MMU_DEVICE_BLOCK_FLAGS;
        map_pmd_entry(pa_kernel_pmd, pa_target, addr, descriptor_flags);
        pa_target += PMD_BLOCK_SIZE;
        addr += PMD_BLOCK_SIZE;
    }
    __asm__ volatile(
        "dsb sy\n"
        "msr ttbr1_el1, %[ttbr1]\n"
        "msr ttbr0_el1, %[ttbr0]\n"
        "msr tcr_el1, %[tcr]\n"
        "msr mair_el1, %[mair]\n"
        "isb\n"
        : /* No C outputs */
        : [ttbr1] "r"(pa_kernel_pgd), [ttbr0] "r"(pa_kernel_pgd),
          [tcr] "r"((uint64_t) TCR_EL1_VALUE), [mair] "r"((uint64_t) MAIR_EL1_VALUE)
        : "memory");
}

DEFINE_MAP_ENTRY(map_pgd_entry, PGD_SHIFT)
DEFINE_MAP_ENTRY(map_pud_entry, PUD_SHIFT)
DEFINE_MAP_ENTRY(map_pmd_entry, PMD_SHIFT)
DEFINE_MAP_ENTRY(map_pte_entry, PTE_SHIFT)
