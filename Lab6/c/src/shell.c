#include "shell.h"

#include "allocator.h"
#include "buddy.h"
#include "config.h"
#include "error.h"
#include "exception.h"
#include "initramfs.h"
#include "mailbox.h"
#include "mini_uart.h"
#include "mmu.h"
#include "power.h"
#include "printf.h"
#include "string.h"
#include "types.h"
#include "util.h"

/***** Private constants *****/

#define SHELL_PROMPT      "$ "
#define SHELL_ERROR_COUNT (sizeof(shell_error_messages) / sizeof(shell_error_messages[0]))

/* The EL0 code and stack share an L3 table, with an unmapped page between them. */
#define USER_CODE_VA  PAGE_SIZE
#define USER_STACK_VA (3 * PAGE_SIZE)

/***** Private types *****/

typedef void (*command_handler_t)(size_t argc, char *argv[]);

typedef struct {
    const char *name;
    const char *usage;
    const char *description;
    command_handler_t handler;
} command_t;

typedef enum {
    SHELL_SUCCESS = 0,
    SHELL_ERROR_COMMAND_TOO_LONG = -1,
    SHELL_ERROR_TOO_MANY_ARGS = -2,
} shell_error_t;

/***** Private data *****/

static const fdt_t *shell_fdt;

static const char *const shell_error_messages[] = {
    "Command is too long.",
    "Too many arguments.",
};

/***** Private function declarations *****/

/** Read a null-terminated line; reject excess input while keeping it editable. */
static shell_error_t shell_read_line(char *buffer, size_t capacity);

/** Erase the visible terminal line and return the cursor to its beginning. */
static void shell_clear_current_line(size_t length);
/** Erase the prompt together with its buffered input. */
static void shell_clear_prompt_line(size_t buffer_length);
/** Restore the prompt and the previously accepted input after an error. */
static void shell_redraw_prompt(const char *buffer);

/** Split spaces in place; argv entries borrow storage from line. */
static shell_error_t shell_parse_args(char *line, char *argv[], size_t capacity, size_t *argc);
/** Return the immutable command table and its entry count. */
static const command_t *shell_get_commands(size_t *count);
/** Find an exact command-name match without a libc string dependency. */
static const command_t *shell_find_command(const char *name);
/** Invoke the selected command or report an unknown command name. */
static void shell_dispatch(size_t argc, char *argv[]);
/** Print the command's argument syntax. */
static void shell_print_usage(const command_t *command);

/** List commands, or show usage and description for one command. */
static void cmd_help(size_t argc, char *argv[]);
/** Print the greeting when invoked without extra arguments. */
static void cmd_hello(size_t argc, char *argv[]);
/** Query board revision, ARM memory, or both through the firmware mailbox. */
static void cmd_mailbox(size_t argc, char *argv[]);
/** Reboot through the watchdog when invoked without extra arguments. */
static void cmd_reboot(size_t argc, char *argv[]);
/** Show the DTB mapping and the RAM/initramfs physical ranges. */
static void cmd_dtb(size_t argc, char *argv[]);
/** List entries in the initramfs archive. */
static void cmd_ls(size_t argc, char *argv[]);
/** Print the bytes of a named archive entry. */
static void cmd_cat(size_t argc, char *argv[]);
/** Show the startup heap bounds, cursor, and remaining space. */
static void cmd_heap(size_t argc, char *argv[]);
/** Allocate a decimal byte count from the startup heap. */
static void cmd_alloc(size_t argc, char *argv[]);
/** Show the buddy allocator's physical range and free blocks by order. */
static void cmd_buddy(size_t argc, char *argv[]);
/** Allocate a buddy block of the requested order and print its kernel VA. */
static void cmd_page_alloc(size_t argc, char *argv[]);
/** Free a raw buddy allocation by its kernel VA. */
static void cmd_page_free(size_t argc, char *argv[]);
/** Allocate the requested byte count from the kernel allocator and print its VA. */
static void cmd_malloc(size_t argc, char *argv[]);
/** Free an allocation made by the malloc command. */
static void cmd_free(size_t argc, char *argv[]);
/** Load and run the Lab 3 EL0 demo from initramfs. */
static void cmd_svc(size_t argc, char *argv[]);
/** Map a flat user image and enter EL0. Return only if setup fails. */
static void run_user_image(const initramfs_file_t *file);
/** Parse a full-width hexadecimal address with an optional 0x prefix. */
static bool shell_parse_hex_address(const char *hex, uintptr_t *address);
/** Print a labeled full-width address through the existing 32-bit formatter. */
static void shell_print_address(const char *label, uintptr_t address);

/** Convert the consecutive negative error codes into message-table entries. */
static const char *shell_error_string(shell_error_t error);
/** Print an error with the shell's common prefix. */
static void shell_print_error(shell_error_t error);

/***** Function implementations *****/

void shell_run(const fdt_t *fdt)
{
    char buffer[CONFIG_SHELL_BUFFER_SIZE];
    char *argv[CONFIG_SHELL_MAX_ARGS];

    shell_fdt = fdt;
    printf("Simple shell ready. Type \"help\" for available commands.\n");

    while (true) {
        size_t argc = 0;
        shell_error_t error;

        printf(SHELL_PROMPT);
        error = shell_read_line(buffer, sizeof(buffer));
        if (error != SHELL_SUCCESS) {
            shell_print_error(error);
            continue;
        }

        error = shell_parse_args(buffer, argv, CONFIG_SHELL_MAX_ARGS, &argc);
        if (error != SHELL_SUCCESS) {
            shell_print_error(error);
            continue;
        }

        if (argc != 0) {
            shell_dispatch(argc, argv);
        }
    }
}

static shell_error_t shell_read_line(char *buffer, size_t capacity)
{
    size_t length = 0;
    buffer[0] = '\0';

    while (true) {
        char c = mini_uart_getc();

        if (c == '\n') {
            printf("\n");
            return SHELL_SUCCESS;
        }

        if (c == '\b' || c == 0x7f) {
            if (length > 0) {
                buffer[--length] = '\0';
                printf("\b \b");
            }
            continue;
        }

        if (c < ' ' || c > '~') {
            continue;
        }

        /* Reserve the terminator; rejected characters must not change the line. */
        if (length + 1 >= capacity) {
            shell_clear_prompt_line(length);
            shell_print_error(SHELL_ERROR_COMMAND_TOO_LONG);
            shell_redraw_prompt(buffer);
            continue;
        }

        buffer[length++] = c;
        buffer[length] = '\0';
        printf("%c", c);
    }
}

static void shell_clear_current_line(size_t length)
{
    printf("\r");
    for (size_t i = 0; i < length; i++) {
        printf(" ");
    }
    printf("\r");
}

static void shell_clear_prompt_line(size_t buffer_length)
{
    shell_clear_current_line(sizeof(SHELL_PROMPT) - 1 + buffer_length);
}

static void shell_redraw_prompt(const char *buffer)
{
    printf(SHELL_PROMPT "%s", buffer);
}

static shell_error_t shell_parse_args(char *line, char *argv[], size_t capacity, size_t *argc)
{
    char *cursor = line;
    *argc = 0;

    while (*cursor != '\0') {
        while (*cursor == ' ') {
            cursor++;
        }
        if (*cursor == '\0') {
            break;
        }
        if (*argc >= capacity) {
            return SHELL_ERROR_TOO_MANY_ARGS;
        }

        argv[(*argc)++] = cursor;
        while (*cursor != '\0' && *cursor != ' ') {
            cursor++;
        }
        if (*cursor != '\0') {
            /* Each argument remains in the caller's line buffer. */
            *cursor++ = '\0';
        }
    }

    return SHELL_SUCCESS;
}

static const command_t *shell_get_commands(size_t *count)
{
    static const command_t commands[] = {
        {"help", "help [command]", "List commands or show help for one command", cmd_help},
        {"hello", "hello", "Print Hello World!", cmd_hello},
        {"mailbox", "mailbox [revision|memory]...", "Print all or selected hardware information", cmd_mailbox},
        {"reboot", "reboot", "Reboot the Raspberry Pi", cmd_reboot},
        {"dtb", "dtb", "Print devicetree RAM and initramfs information", cmd_dtb},
        {"ls", "ls", "List files in the initramfs archive", cmd_ls},
        {"cat", "cat <path>", "Print a file from the initramfs archive", cmd_cat},
        {"heap", "heap", "Show the startup heap state", cmd_heap},
        {"alloc", "alloc <bytes>", "Allocate bytes from the startup heap", cmd_alloc},
        {"buddy", "buddy", "Show free page blocks by order", cmd_buddy},
        {"page_alloc", "page_alloc <order>", "Allocate 2^order contiguous pages", cmd_page_alloc},
        {"page_free", "page_free <hex-va>", "Free a block by its kernel VA", cmd_page_free},
        {"malloc", "malloc <bytes>", "Allocate bytes from the kernel allocator", cmd_malloc},
        {"free", "free <hex-va>", "Free an allocation from malloc", cmd_free},
        {"svc", "svc", "Run the EL0 system call demo", cmd_svc},
    };

    *count = sizeof(commands) / sizeof(commands[0]);
    return commands;
}

static const command_t *shell_find_command(const char *name)
{
    size_t count;
    const command_t *commands = shell_get_commands(&count);

    for (size_t i = 0; i < count; i++) {
        if (strcmp(name, commands[i].name) == 0) {
            return &commands[i];
        }
    }

    return NULL;
}

static void shell_dispatch(size_t argc, char *argv[])
{
    const command_t *command = shell_find_command(argv[0]);
    if (command != NULL) {
        command->handler(argc, argv);
        return;
    }

    printf("Unknown command: %s\n", argv[0]);
}

static void shell_print_usage(const command_t *command)
{
    printf("Usage: %s\n", command->usage);
}

static void cmd_help(size_t argc, char *argv[])
{
    if (argc > 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (argc == 1) {
        size_t count;
        const command_t *commands = shell_get_commands(&count);

        for (size_t i = 0; i < count; i++) {
            printf("%s - %s\n", commands[i].name, commands[i].description);
        }
        return;
    }

    const command_t *command = shell_find_command(argv[1]);
    if (command == NULL) {
        printf("Unknown command: %s\n", argv[1]);
        return;
    }

    shell_print_usage(command);
    printf("%s\n", command->description);
}

static void cmd_hello(size_t argc, char *argv[])
{
    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    printf("Hello World!\n");
}

static void cmd_mailbox(size_t argc, char *argv[])
{
    bool show_revision = argc == 1;
    bool show_memory = argc == 1;
    uint32_t revision;
    uint32_t memory_base;
    uint32_t memory_size;
    mailbox_error_t error;

    for (size_t i = 1; i < argc; i++) {
        if (strcmp(argv[i], "revision") == 0) {
            show_revision = true;
        } else if (strcmp(argv[i], "memory") == 0) {
            show_memory = true;
        } else {
            printf("Unknown mailbox query: %s\n", argv[i]);
            return;
        }
    }

    if (show_revision) {
        error = mailbox_get_board_revision(&revision);
        if (error != MAILBOX_SUCCESS) {
            printf("Mailbox error: %s\n", mailbox_error_string(error));
            return;
        }
        printf("Board revision : 0x%08X\n", revision);
    }
    if (show_memory) {
        error = mailbox_get_arm_memory(&memory_base, &memory_size);
        if (error != MAILBOX_SUCCESS) {
            printf("Mailbox error: %s\n", mailbox_error_string(error));
            return;
        }
        printf("ARM memory base: 0x%08X\n", memory_base);
        printf("ARM memory size: 0x%08X\n", memory_size);
    }
}

static void cmd_reboot(size_t argc, char *argv[])
{
    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    printf("Rebooting...\n");
    power_reboot();
}

static void cmd_dtb(size_t argc, char *argv[])
{
    physical_range_t range;
    fdt_error_t error;

    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (shell_fdt == NULL) {
        printf("FDT unavailable.\n");
        return;
    }

    shell_print_address("DTB PA      ", kernel_virt_to_phys((uintptr_t) shell_fdt->base));
    shell_print_address("DTB VA      ", (uintptr_t) shell_fdt->base);

    error = buddy_read_range_from_fdt(shell_fdt, &range.begin, &range.end);
    if (error == FDT_SUCCESS) {
        shell_print_address("RAM start   ", range.begin);
        shell_print_address("RAM end     ", range.end);
    } else {
        printf("RAM: %s\n", fdt_error_string(error));
    }

    error = initramfs_read_range_from_fdt(shell_fdt, &range.begin, &range.end);
    if (error == FDT_SUCCESS) {
        shell_print_address("initrd start", range.begin);
        shell_print_address("initrd end  ", range.end);
    } else {
        printf("initramfs: %s\n", fdt_error_string(error));
    }
}

static void cmd_ls(size_t argc, char *argv[])
{
    const uint8_t *cursor;
    initramfs_file_t file;
    initramfs_error_t error;

    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    cursor = initramfs_begin();
    while ((error = initramfs_next(&cursor, &file)) == INITRAMFS_SUCCESS) {
        if (strcmp(".", file.name) == 0) {
            continue;
        }

        printf("%s (%u bytes)\n", file.name, (unsigned int) file.size);
    }

    if (error != INITRAMFS_END) {
        printf("Initramfs error: %s\n", initramfs_error_string(error));
    }
}

static void cmd_cat(size_t argc, char *argv[])
{
    const uint8_t *cursor;
    initramfs_file_t file;
    initramfs_error_t error;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    cursor = initramfs_begin();
    while ((error = initramfs_next(&cursor, &file)) == INITRAMFS_SUCCESS) {
        if (!initramfs_path_matches(argv[1], file.name)) {
            continue;
        }

        for (size_t i = 0; i < file.size; i++) {
            printf("%c", file.data[i]);
        }
        if (file.size == 0 || file.data[file.size - 1] != '\n') {
            printf("\n");
        }
        return;
    }

    if (error != INITRAMFS_END) {
        printf("Initramfs error: %s\n", initramfs_error_string(error));
        return;
    }

    printf("File not found: %s\n", argv[1]);
}

static void cmd_heap(size_t argc, char *argv[])
{
    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    shell_print_address("Heap begin VA  ", simple_allocator_begin());
    shell_print_address("Heap current VA", simple_allocator_current());
    shell_print_address("Heap end VA    ", simple_allocator_end());
    printf("Heap remaining: %u bytes\n", (unsigned int) simple_allocator_remaining());
}

static void cmd_alloc(size_t argc, char *argv[])
{
    unsigned long size;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (!strntoul(argv[1], strlen(argv[1]), 10, &size) || size == 0) {
        printf("Invalid size: %s\n", argv[1]);
        return;
    }

    void *ptr = simple_malloc(size);
    if (ptr == NULL) {
        printf("Startup heap has insufficient space.\n");
        return;
    }

    shell_print_address("Allocated VA", (uintptr_t) ptr);
}

static void cmd_buddy(size_t argc, char *argv[])
{
    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (!buddy_is_ready()) {
        printf("Buddy allocator is unavailable.\n");
        return;
    }

    size_t free_pages = 0;

    shell_print_address("Managed begin PA", buddy_begin_pa());
    shell_print_address("Managed end PA", buddy_end_pa());
    for (size_t order = 0; order <= CONFIG_BUDDY_MAX_ORDER; order++) {
        size_t blocks = buddy_free_block_count(order);

        free_pages += blocks << order;
        printf("Order %u free blocks: %u\n", (unsigned int) order, (unsigned int) blocks);
    }
    printf("Free pages: %u\n", (unsigned int) free_pages);
}

static void cmd_page_alloc(size_t argc, char *argv[])
{
    unsigned long order;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (!strntoul(argv[1], strlen(argv[1]), 10, &order) || order > CONFIG_BUDDY_MAX_ORDER) {
        printf("Page order must be between 0 and %u.\n", (unsigned int) CONFIG_BUDDY_MAX_ORDER);
        return;
    }

    void *block = buddy_alloc_order(order);

    if (block == NULL) {
        printf("Buddy allocation failed.\n");
        return;
    }

    shell_print_address("Page block VA", (uintptr_t) block);
}

static void cmd_page_free(size_t argc, char *argv[])
{
    uintptr_t address;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    if (!shell_parse_hex_address(argv[1], &address)) {
        printf("Invalid hexadecimal address: %s\n", argv[1]);
        return;
    }
    if (kernel_allocator_owns_head_page((const void *) address)) {
        printf("Use free with the address returned by malloc.\n");
        return;
    }
    if (!buddy_free_pages((void *) address)) {
        printf("Address is not an allocated page block.\n");
        return;
    }

    printf("Page block freed.\n");
}

static void cmd_malloc(size_t argc, char *argv[])
{
    unsigned long size;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (!strntoul(argv[1], strlen(argv[1]), 10, &size) || size == 0) {
        printf("Invalid size: %s\n", argv[1]);
        return;
    }

    void *address = kernel_malloc(size);

    if (address == NULL) {
        printf("Kernel allocation failed.\n");
        return;
    }
    shell_print_address("Kernel allocation VA", (uintptr_t) address);
}

static void cmd_free(size_t argc, char *argv[])
{
    uintptr_t address;

    if (argc != 2) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }
    if (!shell_parse_hex_address(argv[1], &address)) {
        printf("Invalid hexadecimal address: %s\n", argv[1]);
        return;
    }
    if (address == 0 || !kernel_free((void *) address)) {
        printf("Address is not an active kernel allocation.\n");
        return;
    }
    printf("Kernel allocation freed.\n");
}

static void cmd_svc(size_t argc, char *argv[])
{
    const char *path = "user.img";
    const uint8_t *cursor = initramfs_begin();
    initramfs_file_t file;
    initramfs_error_t error;

    if (argc != 1) {
        shell_print_usage(shell_find_command(argv[0]));
        return;
    }

    while ((error = initramfs_next(&cursor, &file)) == INITRAMFS_SUCCESS) {
        if (!initramfs_path_matches(path, file.name)) {
            continue;
        }
        run_user_image(&file);
        return;
    }

    if (error != INITRAMFS_END) {
        printf("Initramfs error: %s\n", initramfs_error_string(error));
        return;
    }
    printf("File not found: %s\n", path);
}

static void run_user_image(const initramfs_file_t *file)
{
    if (file->size == 0 || file->size > PAGE_SIZE || file->size % sizeof(uint32_t) != 0) {
        printf("Invalid EL0 image size.\n");
        return;
    }

    void *tables = buddy_alloc_order(2);
    if (tables == NULL) {
        printf("Unable to allocate EL0 page tables.\n");
        return;
    }

    void *pages = buddy_alloc_order(1);
    if (pages == NULL) {
        buddy_free_pages(tables);
        printf("Unable to allocate EL0 code and stack.\n");
        return;
    }

    memset(tables, 0, 4 * PAGE_SIZE);
    memset(pages, 0, 2 * PAGE_SIZE);
    memcpy(pages, file->data, file->size);

    uintptr_t pgd = (uintptr_t) tables;
    uintptr_t pud = pgd + PAGE_SIZE;
    uintptr_t pmd = pud + PAGE_SIZE;
    uintptr_t pte = pmd + PAGE_SIZE;
    uintptr_t code_pa = kernel_virt_to_phys((uintptr_t) pages);
    uint64_t flags = DESCRIPTOR_PAGE | DESCRIPTOR_ACCESS_FLAG | DESCRIPTOR_USER_ACCESS |
                     DESCRIPTOR_PRIVILEGED_EXECUTE_NEVER | (MAIR_EL1_NORMAL_NC_IDX << 2);

    map_pgd_entry(pgd, kernel_virt_to_phys(pud), USER_CODE_VA, DESCRIPTOR_TABLE);
    map_pud_entry(pud, kernel_virt_to_phys(pmd), USER_CODE_VA, DESCRIPTOR_TABLE);
    map_pmd_entry(pmd, kernel_virt_to_phys(pte), USER_CODE_VA, DESCRIPTOR_TABLE);
    map_pte_entry(pte, code_pa, USER_CODE_VA, flags | DESCRIPTOR_READ_ONLY);
    map_pte_entry(pte, code_pa + PAGE_SIZE, USER_STACK_VA,
                  flags | DESCRIPTOR_UNPRIVILEGED_EXECUTE_NEVER);

    mmu_install_user_root(kernel_virt_to_phys(pgd));
    el0_enter(USER_CODE_VA, USER_STACK_VA + PAGE_SIZE);
}

static bool shell_parse_hex_address(const char *hex, uintptr_t *address)
{
    unsigned long value;

    if (hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) {
        hex += 2;
    }
    if (*hex == '\0' || !strntoul(hex, strlen(hex), 16, &value)) {
        return false;
    }
    *address = (uintptr_t) value;
    return true;
}

static void shell_print_address(const char *label, uintptr_t address)
{
    printf("%s: 0x%08x%08x\n", label,
           (unsigned int) (address >> 32), (unsigned int) address);
}

static const char *shell_error_string(shell_error_t error)
{
    if (error >= SHELL_SUCCESS) {
        return "Unknown shell error.";
    }

    size_t index = error_code_to_index(error);
    if (index >= SHELL_ERROR_COUNT) {
        return "Unknown shell error.";
    }

    return shell_error_messages[index];
}

static void shell_print_error(shell_error_t error)
{
    printf("Error: %s\n", shell_error_string(error));
}
