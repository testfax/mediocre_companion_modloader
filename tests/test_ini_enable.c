#include "../ini_enable.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wchar.h>
#endif

static unsigned checks;
static unsigned char output[MCM_INI_MAX_BYTES], second[MCM_INI_MAX_BYTES];

static void require(int ok, const char *name) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", name); exit(1); }
}

static void changed(const char *name, const char *input, const char *expected) {
    unsigned size = 0, again = 0;
    const char *why = NULL;
    int status = mcm_transform_extended_luau((const unsigned char *)input, (unsigned)strlen(input),
        output, sizeof(output), &size, &why);
    require(status == 1, name);
    require(size == strlen(expected) && memcmp(output, expected, size) == 0, name);
    status = mcm_transform_extended_luau(output, size, second, sizeof(second), &again, &why);
    require(status == 0 && again == size && memcmp(second, output, size) == 0, name);
}

static void unchanged(const char *name, const char *input) {
    unsigned size = 0;
    const char *why = NULL;
    int status = mcm_transform_extended_luau((const unsigned char *)input, (unsigned)strlen(input),
        output, sizeof(output), &size, &why);
    require(status == 0 && size == strlen(input) && memcmp(output, input, size) == 0, name);
}

static void rejected(const char *name, const unsigned char *input, unsigned size) {
    unsigned written = 99;
    const char *why = NULL;
    require(mcm_transform_extended_luau(input, size, output, sizeof(output), &written, &why) == -1 &&
        written == 0 && why != NULL, name);
}

static void text_tests(void) {
    static const char *truths[] = {"true", "TRUE", "YeS", "on", "ON", "1"};
    unsigned i, count;
    const char *reason;
    char text[100];
    char longest[1024];
    unsigned char binary[] = {'e', 0, 'x', 0};
    changed("new file", "", "extended luau = true\r\n");
    changed("BOM-only file", "\xEF\xBB\xBF", "\xEF\xBB\xBF" "extended luau = true\r\n");
    changed("missing LF key", "# settings\nspawner = false\n", "# settings\nspawner = false\nextended luau = true\n");
    changed("missing CRLF key", "spawner = true\r\n", "spawner = true\r\nextended luau = true\r\n");
    changed("no final newline", "spawner = false", "spawner = false\r\nextended luau = true\r\n");
    changed("LF missing final newline", "# settings\nspawner=true", "# settings\nspawner=true\nextended luau = true\n");
    changed("false value", "extended luau = false\r\n", "extended luau = true\r\n");
    changed("BOM false value", "\xEF\xBB\xBF" "extended luau = false\n", "\xEF\xBB\xBF" "extended luau = true\n");
    changed("case separators and comment", "\tExTeNdEd__LuAu\t =\tFALSE  # keep\r\nspawner = true\r\n",
        "\tExTeNdEd__LuAu\t =\ttrue  # keep\r\nspawner = true\r\n");
    changed("last duplicate disabled", "extended luau=true\nextended_luau=off # last\n",
        "extended luau=true\nextended_luau=true # last\n");
    unchanged("last duplicate enabled", "extended luau=false\nextended_luau=TRUE # last\n");
    changed("comments ignored", "; extended luau=false\n# extended luau=false\n[extended luau=false]\n",
        "; extended luau=false\n# extended luau=false\n[extended luau=false]\nextended luau = true\n");
    changed("sections have no scope", "[first]\nextended luau=false\n[second]\nspawner=false\n",
        "[first]\nextended luau=true\n[second]\nspawner=false\n");
    changed("semicolon is not inline comment", "extended luau=true ; not recognized\n", "extended luau=true\n");
    changed("empty value", "extended luau = # comment\n", "extended luau = true# comment\n");
    changed("empty final value", "extended luau=", "extended luau=true");
    changed("quoted truth is disabled", "extended luau = \"true\"\n", "extended luau = true\n");
    changed("leading underscores", "__extended_luau=false\n", "__extended_luau=true\n");
    changed("trailing underscore significant", "extended_luau_=false\n", "extended_luau_=false\nextended luau = true\n");
    changed("UTF-8 comments preserved", "# caf\xC3\xA9\nspawner=false\n", "# caf\xC3\xA9\nspawner=false\nextended luau = true\n");
    changed("mixed line endings preserved", "# notes\r\nextended luau=false\nspawner=true\r\n",
        "# notes\r\nextended luau=true\nspawner=true\r\n");
    for (i = 0; i < sizeof(truths) / sizeof(truths[0]); ++i) {
        snprintf(text, sizeof(text), "extended luau = %s # preserve\r\n", truths[i]);
        unchanged("accepted truthy value", text);
    }
    unchanged("BOM enabled", "\xEF\xBB\xBF" "extended_luau = yes\r\n");
    rejected("UTF-16 BOM", (const unsigned char *)"\xFF\xFE", 2);
    rejected("UTF-16 without BOM", binary, sizeof(binary));
    rejected("truncated UTF-8", (const unsigned char *)"# \xE2\x82", 4);
    rejected("overlong UTF-8", (const unsigned char *)"# \xC0\xAF", 4);
    rejected("UTF-8 surrogate", (const unsigned char *)"# \xED\xA0\x80", 5);
    rejected("UTF-8 out of range", (const unsigned char *)"# \xF4\x90\x80\x80", 6);
    memset(longest, 'x', sizeof(longest)); longest[0] = '#'; longest[1023] = '\n';
    rejected("long physical line", (const unsigned char *)longest, sizeof(longest));
    longest[1022] = '\n'; longest[1023] = 0;
    count = 0;
    require(mcm_transform_extended_luau((const unsigned char *)longest, 1023, output, sizeof(output), &count, &reason) == 1,
        "maximum supported physical line");
    memset(second, '\n', sizeof(second));
    rejected("oversize result", second, sizeof(second));
    rejected("oversize declared input", second, MCM_INI_MAX_BYTES + 1);
    count = 0;
    require(mcm_transform_extended_luau(NULL, 0, output, sizeof(output), &count, &reason) == 1 && count == sizeof("extended luau = true\r\n") - 1,
        "empty input pointer with zero length");
    require(mcm_transform_extended_luau(NULL, 1, output, sizeof(output), &count, &reason) == -1,
        "invalid input pointer");
    require(mcm_transform_extended_luau((const unsigned char *)"", 0, output, 1, &count, &reason) == -1 && count == 0,
        "small output buffer");
}

#ifdef _WIN32
static wchar_t root[1024], directory[1024], config[1024], outside[1024];
static char last_log[512];

static void log_message(const char *message) { snprintf(last_log, sizeof(last_log), "%s", message); }

static void cleanup(void) {
    WIN32_FIND_DATAW data;
    wchar_t pattern[1100], path[1400];
    HANDLE search;
    if (!root[0]) return;
    SetFileAttributesW(config, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(config); RemoveDirectoryW(config); DeleteFileW(outside);
    swprintf(pattern, sizeof(pattern) / sizeof(pattern[0]), L"%ls\\*", directory);
    search = FindFirstFileW(pattern, &data);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
            swprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls", directory, data.cFileName);
            SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(path); RemoveDirectoryW(path);
        } while (FindNextFileW(search, &data));
        FindClose(search);
    }
    RemoveDirectoryW(directory); RemoveDirectoryW(root);
}

static int ensure(void) { return mcm_ensure_extended_luau((const unsigned short *)root, log_message); }

static void write_file(const wchar_t *path, const char *bytes, DWORD size) {
    DWORD written = 0;
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    require(file != INVALID_HANDLE_VALUE, "create test fixture");
    require(WriteFile(file, bytes, size, &written, NULL) && written == size, "write test fixture");
    CloseHandle(file);
}

static void file_equals(const wchar_t *path, const char *expected, DWORD size) {
    DWORD read = 0, file_size;
    HANDLE file = CreateFileW(path, GENERIC_READ, 7, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    require(file != INVALID_HANDLE_VALUE, "open test fixture");
    file_size = GetFileSize(file, NULL);
    require(file_size == size && size <= sizeof(output) && ReadFile(file, output, size, &read, NULL) &&
        read == size && memcmp(output, expected, size) == 0, "file bytes preserved/updated correctly");
    CloseHandle(file);
}

static void no_staging(void) {
    WIN32_FIND_DATAW data;
    wchar_t pattern[1100];
    HANDLE search;
    swprintf(pattern, sizeof(pattern) / sizeof(pattern[0]), L"%ls\\*", directory);
    search = FindFirstFileW(pattern, &data);
    require(search != INVALID_HANDLE_VALUE, "list config directory");
    do {
        if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
        require(!wcscmp(data.cFileName, L"mod_loader.ini"), "temporary config file cleaned up");
    } while (FindNextFileW(search, &data));
    FindClose(search);
}

static void windows_tests(void) {
    wchar_t temp[1024];
    DWORD length;
    HANDLE file, locked;
    FILETIME fixed = {0x12345678, 0x01db0000};
    WIN32_FILE_ATTRIBUTE_DATA attrs;
    int lock_result;
    const char before[] = "# preserve\r\nspawner = true\r\nextended luau = false # keep\r\nmodder mode = false\r\n";
    const char after[] = "# preserve\r\nspawner = true\r\nextended luau = true # keep\r\nmodder mode = false\r\n";
    length = GetTempPathW(sizeof(temp) / sizeof(temp[0]), temp);
    require(length > 0 && length < sizeof(temp) / sizeof(temp[0]), "find temp directory");
    require(GetTempFileNameW(temp, L"mcm", 0, root) != 0, "reserve fixture directory name");
    DeleteFileW(root);
    require(CreateDirectoryW(root, NULL) != 0, "create fixture directory");
    swprintf(directory, sizeof(directory) / sizeof(directory[0]), L"%ls\\mod_configs", root);
    swprintf(config, sizeof(config) / sizeof(config[0]), L"%ls\\mod_loader.ini", directory);
    swprintf(outside, sizeof(outside) / sizeof(outside[0]), L"%ls\\outside.ini", root);
    atexit(cleanup);

    require(ensure(), "first launch creates config and directory");
    file_equals(config, "extended luau = true\r\n", sizeof("extended luau = true\r\n") - 1);
    no_staging();
    write_file(config, before, sizeof(before) - 1);
    require(ensure(), "disabled config is enabled");
    file_equals(config, after, sizeof(after) - 1);
    no_staging();

    file = CreateFileW(config, FILE_WRITE_ATTRIBUTES, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    require(file != INVALID_HANDLE_VALUE && SetFileTime(file, NULL, NULL, &fixed), "set stable fixture timestamp");
    CloseHandle(file);
    require(ensure(), "enabled config succeeds");
    require(GetFileAttributesExW(config, GetFileExInfoStandard, &attrs) && CompareFileTime(&fixed, &attrs.ftLastWriteTime) == 0,
        "enabled config timestamp unchanged");
    require(SetFileAttributesW(config, FILE_ATTRIBUTE_READONLY), "make fixture read-only");
    require(ensure(), "enabled read-only config succeeds without write");
    require(GetFileAttributesW(config) & FILE_ATTRIBUTE_READONLY, "read-only attribute preserved");
    SetFileAttributesW(config, FILE_ATTRIBUTE_NORMAL);

    write_file(config, before, sizeof(before) - 1);
    require(SetFileAttributesW(config, FILE_ATTRIBUTE_READONLY), "make disabled fixture read-only");
    require(!ensure(), "disabled read-only config reports failure");
    file_equals(config, before, sizeof(before) - 1);
    no_staging();
    SetFileAttributesW(config, FILE_ATTRIBUTE_NORMAL);

    locked = CreateFileW(config, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    require(locked != INVALID_HANDLE_VALUE, "hold file against rename");
    lock_result = ensure();
    CloseHandle(locked);
    require(!lock_result, "rename-blocked config reports failure");
    file_equals(config, before, sizeof(before) - 1);
    no_staging();

    write_file(config, "\xFF\xFE", 2);
    require(!ensure(), "unsupported encoding reports failure");
    file_equals(config, "\xFF\xFE", 2);
    no_staging();
    DeleteFileW(config);
    require(CreateDirectoryW(config, NULL), "create directory named as config");
    require(!ensure() && (GetFileAttributesW(config) & FILE_ATTRIBUTE_DIRECTORY), "directory target rejected and retained");
    RemoveDirectoryW(config);

    write_file(outside, before, sizeof(before) - 1);
    if (CreateSymbolicLinkW(config, outside, SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        require(!ensure(), "reparse config target rejected");
        file_equals(outside, before, sizeof(before) - 1);
        DeleteFileW(config);
    } else puts("SKIP: symlink creation unavailable; reparse test not executed.");
    puts("Windows filesystem tests passed.");
}
#endif

int main(void) {
    text_tests();
#ifdef _WIN32
    windows_tests();
#else
    puts("Windows filesystem tests require Windows/Wine.");
#endif
    printf("%u INI updater checks passed.\n", checks);
    return 0;
}
