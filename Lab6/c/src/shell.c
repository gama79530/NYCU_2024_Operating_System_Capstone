#include "shell.h"

#include "config.h"
#include "mini_uart.h"
#include "printf.h"
#include "types.h"

/***** Private constants *****/

#define SHELL_PROMPT "$ "
#define SHELL_ERROR_COUNT (sizeof(shell_error_messages) / sizeof(shell_error_messages[0]))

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

static const char *const shell_error_messages[] = {
    "Command is too long.",
    "Too many arguments.",
};

/***** Private function declarations *****/

static const char *shell_error_string(shell_error_t error);
static void shell_print_error(shell_error_t error);
static void shell_clear_current_line(size_t length);
static void shell_clear_prompt_line(size_t buffer_length);
static void shell_redraw_prompt(const char *buffer);
static shell_error_t shell_read_line(char *buffer, size_t capacity);
static shell_error_t shell_parse_args(char *line, char *argv[], size_t capacity, size_t *argc);
static const command_t *shell_get_commands(size_t *count);
static const command_t *shell_find_command(const char *name);
static void shell_print_usage(const command_t *command);
static void shell_dispatch(size_t argc, char *argv[]);
static void cmd_help(size_t argc, char *argv[]);
static void cmd_hello(size_t argc, char *argv[]);

/***** Function implementations *****/

void shell_run(void)
{
    char buffer[CONFIG_SHELL_BUFFER_SIZE];
    char *argv[CONFIG_SHELL_MAX_ARGS];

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

static const char *shell_error_string(shell_error_t error)
{
    if (error >= SHELL_SUCCESS) {
        return "Unknown shell error.";
    }

    size_t index = (size_t) (-error - 1);
    if (index >= SHELL_ERROR_COUNT) {
        return "Unknown shell error.";
    }

    return shell_error_messages[index];
}

static void shell_print_error(shell_error_t error)
{
    printf("Error: %s\n", shell_error_string(error));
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
    };

    *count = sizeof(commands) / sizeof(commands[0]);
    return commands;
}

static const command_t *shell_find_command(const char *name)
{
    size_t count;
    const command_t *commands = shell_get_commands(&count);

    for (size_t i = 0; i < count; i++) {
        const char *left = name;
        const char *right = commands[i].name;

        while (*left != '\0' && *left == *right) {
            left++;
            right++;
        }
        if (*left == *right) {
            return &commands[i];
        }
    }

    return NULL;
}

static void shell_print_usage(const command_t *command)
{
    printf("Usage: %s\n", command->usage);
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
