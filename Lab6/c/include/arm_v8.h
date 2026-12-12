#ifndef LAB6_C_ARM_V8_H
#define LAB6_C_ARM_V8_H

/* armv8_a_architecture_reference_manual: D8.2.32, p1923
 * HCR_EL2, Hypervisor Configuration Register.
 * RW[31] controls the execution state for EL1.
 */
#define HCR_EL2_RW_AARCH64                       (1UL << 31)

/* armv8_a_architecture_reference_manual: C4.3.18, p283
 * SPSR_EL2, Saved Program Status Register (EL2).
 * M[3:0] = 0101 means returning to EL1h.
 * D/A/I/F mask debug, SError, IRQ and FIQ while entering EL1.
 */
#define SPSR_EL2_MODE_EL1H                       (0b0101)
#define SPSR_EL2_MASK_FIQ                        (1 << 6)
#define SPSR_EL2_MASK_IRQ                        (1 << 7)
#define SPSR_EL2_MASK_SERROR                     (1 << 8)
#define SPSR_EL2_MASK_DEBUG                      (1 << 9)
#define SPSR_EL2_DAIF_MASKED                     (SPSR_EL2_MASK_DEBUG | \
                                                  SPSR_EL2_MASK_SERROR | \
                                                  SPSR_EL2_MASK_IRQ | \
                                                  SPSR_EL2_MASK_FIQ)

/* armv8_a_architecture_reference_manual.pdf: D5.4.1, p1772 */
#define DESCRIPTOR_BLOCK                         0x01           // block at L1–L2
#define DESCRIPTOR_TABLE                         0x03           // next-level table at L0–L2

/* armv8_a_architecture_reference_manual.pdf: D5.4.2, p1775 */
#define DESCRIPTOR_PAGE                          0x03           // page at L3

/* armv8_a_architecture_reference_manual.pdf: D5.4.3, p1776 */
#define DESCRIPTOR_ACCESS_PERMISSION             (1 << 6)       // AP, bits[7:6]
#define DESCRIPTOR_ACCESS_FLAG                   (1 << 10)      // AF, bit[10]

/* armv8_a_architecture_reference_manual.pdf:
 * - D5.4.3, p1776
 * - D8.2.61, p1990
 * - E2.8.2, p2360
 */
#define MAIR_EL1_DEVICE_nGnRnE                    0x00          // Device non-Gathering, non-Reordering, No Early write acknowledgement
#define MAIR_EL1_NORMAL_NC                        0x44          // Normal Memory, Outer Non-Cacheable + Normal memory, Inner Non-Cacheable
#define MAIR_EL1_DEVICE_nGnRnE_IDX                0
#define MAIR_EL1_NORMAL_NC_IDX                    1

/* armv8_a_architecture_reference_manual.pdf: D8.2.79, p2025 */
#define SCTLR_EL1_EE_LITTLE_ENDIAN                (0 << 25)
#define SCTLR_EL1_EOE_LITTLE_ENDIAN               (0 << 24)
#define SCTLR_EL1_I_CACHE_DISABLED                (0 << 12)
#define SCTLR_EL1_CACHE_DISABLED                  (0 << 2)
#define SCTLR_EL1_MMU_DISABLED                    (0 << 0)
#define SCTLR_EL1_MMU_ENABLED                     (1 << 0)

#endif
