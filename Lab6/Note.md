# Lab 6 Note

We will work through the Lab 1-5 development process again. The main difference
is that the MMU and virtual memory will be part of the design from the beginning.

Further details will be added as we progress.

## Implementation Roadmap: Labs 1-6

Start from a minimal system and gradually complete all basic and advanced exercises
in Labs 1-6, including both Video Player sections. Introduce MMU support early
instead of rebuilding the MMU-less process model and replacing it later.

Prefer one exercise per step. Combine closely related work where it produces a
coherent checkpoint, and split larger exercises into separately verifiable parts.
Earlier implementations remain references for code that can be reused after review.

- `LabN-BM` means Basic Exercise M in Lab N.
- `LabN-AM` means Advanced Exercise M in Lab N.
- `(partial)` identifies a subset; the later `(complete)` step finishes that exercise.
- `Lab5-Video` and `Lab6-Video` label the unnumbered Video Player sections.
- All steps are planned; the checkpoints below are not completed verification results.

### Steps 1-7: Minimal Kernel and Kernel Virtual Memory

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 1 | Basic boot, BSS clearing, stack setup, EL2-to-EL1 transition, and a minimal exception framework | **Lab1-B1** + **Lab3-B1 (partial)** | Reach EL1 with an initialized stack and exception vectors |
| 2 | Polling Mini UART and basic diagnostic output | **Lab1-B2** | Print and receive characters before enabling the MMU |
| 3 | TCR, MAIR, bootstrap page tables, and identity mapping | **Lab6-B1 (partial)** | Enable the MMU while UART output continues to work |
| 4 | High kernel addresses and finer mappings for Normal RAM and Device MMIO | **Lab6-B1 (complete)** | Execute at high kernel VAs with working stack, vectors, and UART |
| 5 | Minimal shell and full-width address output | **Lab1-B3** | Run help and hello commands |
| 6 | Mailbox communication with explicitly converted, aligned buffers | **Lab1-B4** | Read board revision and ARM memory information |
| 7 | Watchdog-based reboot command | **Lab1-A1** | Reboot real hardware; record QEMU limitations separately |

Pull the EL2-to-EL1 setup and minimal exception diagnostics forward from Lab3-B1
because they are needed for EL1 MMU bring-up. Complete user-mode exception handling
at Step 13. Bootstrap page tables use reserved, page-aligned storage so these early
steps do not depend on an allocator that has not been implemented yet.

### Steps 8-10: Loading and Resource Discovery

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 8 | DTB traversal and property lookup | **Lab2-A2** | Preserve the DTB handoff address and read firmware properties |
| 9 | CPIO archive parsing through mapped kernel pointers | **Lab2-B2** | Discover the initramfs range, find files, and print their contents |
| 10 | Simple startup allocation with explicit address/alignment conventions | **Lab2-B3** | Allocate usable kernel memory without depending on buddy |

The bootloader can remain MMU-off. Its physical relocation is separate from the
kernel's virtual mappings. Read firmware structures through mapped pointers while
keeping the physical address values decoded from their properties distinct.

### Steps 11-12: Memory Allocation

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 11 | Efficient physical page allocation with boot reservations and startup metadata | **Lab4-B1**, **Lab4-A1**, **Lab4-A2**, **Lab4-A3** | Manage DTB-described RAM below the device mapping, protect reserved frames, and split and coalesce through per-order free lists |
| 12 | Dynamic allocation for small objects and larger requests | **Lab4-B2** | Allocate/free through kernel VAs and release backing frames correctly |

Step 11 follows Lab 5's startup flow. Boot reads the first contiguous RAM range
from `/memory@0` or `/memory` via the generic FDT property API and passes it to
buddy with separate reservations for the spin table, kernel stack, kernel image,
BSS, bootstrap page tables, startup heap, DTB, and initramfs. Boot registers the
initramfs with the CPIO reader before buddy initialization. Buddy clips the RAM
range at the device mapping and uses physical frame indices with kernel virtual
addresses for free-list links. This boot path assumes one RAM bank and does not
enumerate additional firmware carve-outs.

The startup heap's entire range, `[SIMPLE_HEAP_BEGIN, SIMPLE_HEAP_END)`, is
**RESERVED** from buddy allocation. Boot checks that the DTB and initramfs
do not overlap the startup heap before handing the reservations to buddy.
Buddy allocates its frame metadata from the heap. The startup allocator has
no reclamation mechanism and can still use the unused tail of the heap.

Use `buddy` to see the managed physical range and free blocks by order,
`page_alloc <order>` to allocate contiguous 4 KiB frames, and
`page_free <hex-va>` to release a block. After freeing all test allocations,
`buddy` should show the original free-page total and order counts.

Step 12 adds `malloc <bytes>` and `free <hex-va>`. Small allocations use
8-byte-aligned chunks from size-class pools, with sizes up to 1536 bytes.
Each pool acquires pages from buddy and returns a page when its last live
chunk is freed. Larger allocations round the payload and its header up to
the smallest fitting buddy order. The allocator keeps an ownership bitmap
in the startup heap and handles allocation and free on the boot core.

Complete allocation before introducing allocator-backed timer queues, deferred
tasks, and process objects. Frame ownership should allow later sharing, but COW
reference-counting behavior is implemented at Step 26.

### Steps 13-17: Exceptions and Interrupts

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 13 | User code/stack mappings, EL0 entry, SVC handling, and full context save/restore | **Lab3-B1 (complete)** + **Lab6-B2 (partial)** | Run a small EL0 program, enter the mapped EL1 handler, and resume correctly |
| 14 | Core timer interrupt and rearming | **Lab3-B2** | Interrupt EL0 execution, report elapsed time, and rearm for two seconds later |
| 15 | UART RX/TX interrupts and asynchronous buffers | **Lab3-B3** | Operate UART without continuous polling |
| 16 | One-shot timer multiplexing and nonblocking timeout commands | **Lab3-A1** | Execute multiple timeouts in the expected order |
| 17 | Deferred tasks, nested interrupts, and priority-based task preemption | **Lab3-A2** | Allow higher-priority work to interrupt lower-priority processing without corrupting context |

Step 13 needs one user execution context, not a complete process system. Establish
fault diagnostics here, but defer demand allocation until regions and process
lifecycle handling exist. Keep vectors, kernel stacks, callbacks, and their data
mapped throughout interrupt and exception handling.

Run `svc` to load `user.img` from initramfs. The existing Lab 3 demo runs on
a read-only executable page with a writable, non-executable stack and an unmapped
guard page. The SVC handler prints the values 1 through 5 as the program resumes
after each call. The demo then loops in EL0, so reboot to run it again. If a
synchronous fault occurs, the kernel prints its diagnostics and halts.

### Steps 18-23: Threads, Processes, and Integration

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 18 | Kernel threads, cooperative round-robin switching, idle thread, and zombie reclamation | **Lab5-B1** | Run multiple yielding threads and reclaim their resources after completion |
| 19 | Timer-driven kernel preemption and critical-section protection | **Lab5-B2 (partial)** | Share the CPU between threads that never voluntarily yield |
| 20 | Per-process address spaces, user scheduling/preemption, and getpid/UART syscalls | **Lab5-B2 (partial)** + **Lab6-B2 (partial)** | Run separate processes at the same user VAs with independent backing memory |
| 21 | Exec, eager-copy fork, exit, kill, user mailbox calls, and complete cleanup | **Lab5-B2 (complete)** + **Lab6-B2 (complete)** | Preserve process isolation and correctly reclaim page tables and backing memory |
| 22 | Signal registration/delivery, user handler stacks, and return trampolines | **Lab5-A1** | Execute registered handlers in EL0 and restore interrupted context |
| 23 | Video Player, display mappings, timer access, and interactive process operations | **Lab5-Video** + **Lab6-Video** | Run the Lab 6 test program with video playback and a responsive user shell |

Implement address-space switching alongside user scheduling. Keep kernel stacks and
metadata accessible through shared kernel mappings. Fork preserves user VAs and
copies private writable memory; it does not scan and relocate stack values.

Reserve syscall number 10 for mmap when designing the syscall ABI, and choose a
nonconflicting internal sigreturn number. Complete signals before the full Video
Player integration checkpoint.

At Step 23, all Lab 1-5 functionality and the basic Lab 6 VM integration are covered.
The roadmap continues through the remaining Lab 6 advanced exercises below.

### Steps 24-26: Advanced Virtual Memory

| Step | Implementation | Exercise coverage | Completion checkpoint |
| --- | --- | --- | --- |
| 24 | Anonymous regions, protection, and the mmap syscall | **Lab6-A1** | Handle address selection, alignment, overlap, and access protection |
| 25 | Fault-driven allocation and invalid-access termination | **Lab6-A2** | Allocate backing pages on demand and terminate the process on illegal access |
| 26 | Copy-on-write fork and shared-frame reference counting | **Lab6-A3** | Resolve writes to shared pages correctly; repeat process, mailbox, and Video Player checks |

These are part of the full Lab 1-6 route. The final checkpoint requires all earlier
capabilities to continue working with demand paging and COW enabled.

## Roadmap Sources

- [Lab 1 spec](../Lab1/spec.pdf)
- [Lab 2 spec](../Lab2/spec.pdf)
- [Lab 3 spec](../Lab3/spec.pdf)
- [Lab 4 spec](../Lab4/spec.pdf)
- [Lab 5 spec](../Lab5/spec.pdf)
- [Lab 6 spec](spec.pdf)
