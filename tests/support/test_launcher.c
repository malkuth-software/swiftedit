/* A test program whose code lives in a shared runner (cmake/TestRunners.cmake).
 *
 * It runs `SWIFTEDIT_TEST_RUNNER SWIFTEDIT_TEST_PROGRAM <its arguments>` and
 * returns the runner's exit status, so every add_test, test property and
 * path that names the program is unchanged.
 *
 * POSIX: the launcher replaces itself with the runner (execv), so ctest sees
 * the runner's status and signals directly.
 * Windows: the launcher passes the tail of its own command line through
 * unchanged (no re-quoting, so arguments with spaces or quotes arrive as
 * they were given), waits for the runner and returns its exit code, crash
 * codes included. ctest's timeout kills the whole process tree.
 *
 * Inputs (compile definitions): SWIFTEDIT_TEST_RUNNER, the runner's path as
 * a string literal; SWIFTEDIT_TEST_PROGRAM, this program's name, the
 * runner's first argument. */

#include <stdio.h>
#include <stdlib.h>

#if defined(_WIN32)
#include <windows.h>

#define SWIFTEDIT_WIDE_LITERAL(text) L##text
#define SWIFTEDIT_WIDE(text) SWIFTEDIT_WIDE_LITERAL(text)

static const wchar_t runner_path[] = SWIFTEDIT_WIDE(SWIFTEDIT_TEST_RUNNER);
static const wchar_t program_name[] = SWIFTEDIT_WIDE(SWIFTEDIT_TEST_PROGRAM);

static size_t wide_length(const wchar_t* const text) {
    size_t length = 0;
    while (text[length] != L'\0') {
        length = length + 1U;
    }
    return length;
}

/* The command line after argv[0], by the C runtime's rule for the program
 * name: a quoted name ends at the next quote, an unquoted one at the first
 * space or tab. The result keeps its leading separator. */
static const wchar_t* arguments_after_program(const wchar_t* const command_line) {
    const wchar_t* cursor = command_line;
    if (*cursor == L'"') {
        cursor = cursor + 1;
        while (*cursor != L'\0' && *cursor != L'"') {
            cursor = cursor + 1;
        }
        if (*cursor == L'"') {
            cursor = cursor + 1;
        }
    } else {
        while (*cursor != L'\0' && *cursor != L' ' && *cursor != L'\t') {
            cursor = cursor + 1;
        }
    }
    return cursor;
}

static void append_wide(wchar_t* const destination, size_t* const position, const wchar_t* const text) {
    const size_t length = wide_length(text);
    for (size_t index = 0; index < length; ++index) {
        destination[*position + index] = text[index];
    }
    *position = *position + length;
}

int main(void) {
    const wchar_t* const tail = arguments_after_program(GetCommandLineW());
    /* "runner" program<tail> and the terminator. */
    const size_t capacity = wide_length(runner_path) + wide_length(program_name) + wide_length(tail) + 4U;
    wchar_t* const command = (wchar_t*)calloc(capacity, sizeof(wchar_t));
    if (command == NULL) {
        fputs("test launcher: out of memory\n", stderr);
        return 2;
    }
    size_t position = 0;
    append_wide(command, &position, L"\"");
    append_wide(command, &position, runner_path);
    append_wide(command, &position, L"\" ");
    append_wide(command, &position, program_name);
    append_wide(command, &position, tail);
    command[position] = L'\0';

    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process = {0};
    const BOOL created = CreateProcessW(runner_path, command, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process);
    free(command);
    if (!created) {
        fprintf(stderr, "test launcher: cannot start %s (error %lu)\n", SWIFTEDIT_TEST_RUNNER,
                (unsigned long)GetLastError());
        return 2;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD status = 2;
    if (!GetExitCodeProcess(process.hProcess, &status)) {
        status = 2;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return (int)status;
}

#else
#include <unistd.h>

int main(int argument_count, char** arguments) {
    /* The runner, this program's name, its arguments and the terminator. */
    const size_t slots = (size_t)argument_count + 2U;
    char** const forwarded = (char**)calloc(slots, sizeof(char*));
    if (forwarded == NULL) {
        fputs("test launcher: out of memory\n", stderr);
        return 2;
    }
    forwarded[0] = (char*)SWIFTEDIT_TEST_RUNNER;
    forwarded[1] = (char*)SWIFTEDIT_TEST_PROGRAM;
    for (int index = 1; index < argument_count; ++index) {
        forwarded[index + 1] = arguments[index];
    }
    forwarded[slots - 1U] = NULL;
    execv(SWIFTEDIT_TEST_RUNNER, forwarded);
    perror("test launcher: " SWIFTEDIT_TEST_RUNNER);
    free(forwarded);
    return 2;
}
#endif
