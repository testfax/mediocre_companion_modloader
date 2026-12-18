/* Executes the production sync functions against deterministic Win32 filesystem
   shims. This is a logic regression harness, not a Windows API conformance test. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef MCM_PRODUCTION_SOURCE
#error Define MCM_PRODUCTION_SOURCE to the actual companion C file
#endif
#define __declspec(x)
#include MCM_PRODUCTION_SOURCE

#define MAX_NODES 256
#define MAX_HANDLES 1024
#define PATH_CAP 2048
#define LOG_CAP 65536

typedef struct {
    char path[PATH_CAP];
    D attrs;
    unsigned char *bytes;
    size_t size;
    int used;
} TestNode;
typedef struct {
    int kind, used, node, count, cursor;
    size_t position;
    int entries[MAX_NODES];
} TestHandle;

static TestNode nodes[MAX_NODES];
static TestHandle handles[MAX_HANDLES];
static D test_error;
static unsigned copy_calls, move_calls, source_marker_copies;
static U test_tick = 1000;
static const char *fail_copy_leaf;
static char captured_logs[LOG_CAP];
static size_t captured_length;
static const W *src = L"C:\\pack\\vehicle";
static const W *mods = L"C:\\profile\\mods";
static const W *work = L"C:\\profile\\.dt-pack-manager";
static const W *name = L"vehicle";

static char lower_ascii(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}
static int path_equal(const char *a, const char *b) {
    while (*a && *b) {
        if (lower_ascii(*a++) != lower_ascii(*b++)) return 0;
    }
    return *a == *b;
}
static int path_prefix(const char *path, const char *prefix) {
    while (*prefix) {
        if (!*path || lower_ascii(*path++) != lower_ascii(*prefix++)) return 0;
    }
    return *path == 0 || *path == '\\';
}
static void narrow(char *out, const W *in) {
    size_t i = 0;
    while (in[i]) {
        if (i + 1 >= PATH_CAP || in[i] > 127) {
            fputs("unsupported test fixture path\n", stderr);
            exit(2);
        }
        out[i] = (char)in[i];
        i++;
    }
    out[i] = 0;
}
static void wide(W *out, const char *in, size_t capacity) {
    size_t i = 0;
    while (in[i]) {
        if (i + 1 >= capacity) { fputs("fixture path too long\n", stderr); exit(2); }
        out[i] = (unsigned char)in[i];
        i++;
    }
    out[i] = 0;
}
static const char *leaf(const char *path) {
    const char *p = strrchr(path, '\\');
    return p ? p + 1 : path;
}
static int lookup(const char *path) {
    for (int i = 0; i < MAX_NODES; i++)
        if (nodes[i].used && path_equal(nodes[i].path, path)) return i;
    return -1;
}
static int parent_exists(const char *path) {
    char parent[PATH_CAP];
    const char *p = strrchr(path, '\\');
    if (!p) return 0;
    size_t n = (size_t)(p - path);
    memcpy(parent, path, n); parent[n] = 0;
    int i = lookup(parent);
    return i >= 0 && (nodes[i].attrs & DIR) && !(nodes[i].attrs & RP);
}
static int put_node(const char *path, D attrs, const void *bytes, size_t size) {
    int i = lookup(path);
    if (i < 0) {
        for (i = 0; i < MAX_NODES && nodes[i].used; i++) {}
        if (i == MAX_NODES) { fputs("fixture node capacity exceeded\n", stderr); exit(2); }
        memset(&nodes[i], 0, sizeof(nodes[i]));
        nodes[i].used = 1;
        snprintf(nodes[i].path, sizeof(nodes[i].path), "%s", path);
    }
    free(nodes[i].bytes);
    nodes[i].bytes = NULL;
    nodes[i].attrs = attrs;
    nodes[i].size = size;
    if (size) {
        nodes[i].bytes = (unsigned char *)malloc(size);
        if (!nodes[i].bytes) exit(2);
        memcpy(nodes[i].bytes, bytes, size);
    }
    return i;
}
static void put_text(const char *path, const char *bytes) {
    put_node(path, 0x20, bytes, strlen(bytes));
}
static H new_handle(int kind, int node) {
    for (int i = 0; i < MAX_HANDLES; i++) {
        if (!handles[i].used) {
            memset(&handles[i], 0, sizeof(handles[i]));
            handles[i].kind = kind; handles[i].node = node; handles[i].used = 1;
            return &handles[i];
        }
    }
    test_error = 4;
    return BAD;
}
static void capture_log(const char *mod, const char *format, ...) {
    (void)mod;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(captured_logs + captured_length,
        LOG_CAP - captured_length, format, args);
    va_end(args);
    if (n < 0 || (size_t)n + 2 >= LOG_CAP - captured_length) exit(2);
    captured_length += (size_t)n;
    captured_logs[captured_length++] = '\n';
    captured_logs[captured_length] = 0;
    test_error = 998; /* Logging must not be consulted for the failed API's error. */
}
static const API test_api = { .version = 5, .Log = capture_log };

D GetLastError(void) { return test_error; }
D GetFileAttributesW(const W *path) {
    char p[PATH_CAP]; narrow(p, path);
    int i = lookup(p);
    if (i < 0) { test_error = 2; return INVALID; }
    test_error = 997;
    return nodes[i].attrs;
}
B CreateDirectoryW(const W *path, void *security) {
    (void)security;
    char p[PATH_CAP]; narrow(p, path);
    if (lookup(p) >= 0) { test_error = 183; return 0; }
    if (!parent_exists(p)) { test_error = 3; return 0; }
    put_node(p, DIR, NULL, 0);
    test_error = 997;
    return 1;
}
H CreateFileW(const W *path, D access, D share, void *security,
              D disposition, D attrs, H template_file) {
    (void)share; (void)security; (void)attrs; (void)template_file;
    char p[PATH_CAP]; narrow(p, path);
    int i = lookup(p);
    if (i >= 0 && (nodes[i].attrs & (DIR | RP))) { test_error = 5; return BAD; }
    if (disposition == 1) { /* CREATE_NEW */
        if (i >= 0) { test_error = 80; return BAD; }
        if (!parent_exists(p)) { test_error = 3; return BAD; }
        i = put_node(p, 0x20, NULL, 0);
    } else if (disposition == 2) { /* CREATE_ALWAYS */
        if (!parent_exists(p)) { test_error = 3; return BAD; }
        i = put_node(p, 0x20, NULL, 0);
    } else if (disposition != 3 || i < 0) {
        test_error = 2; return BAD;
    }
    if ((access & 0x40000000UL) && (nodes[i].attrs & 1)) { test_error = 5; return BAD; }
    test_error = 997;
    return new_handle(1, i);
}
B ReadFile(H handle, void *buffer, D capacity, D *written, void *overlapped) {
    (void)overlapped;
    TestHandle *h = (TestHandle *)handle;
    if (!h || h == BAD || !h->used || h->kind != 1) { test_error = 6; return 0; }
    TestNode *n = &nodes[h->node];
    size_t size = n->size - h->position;
    if (size > capacity) size = capacity;
    if (size) memcpy(buffer, n->bytes + h->position, size);
    h->position += size; *written = (D)size;
    test_error = 997;
    return 1;
}
B WriteFile(H handle, const void *buffer, D size, D *written, void *overlapped) {
    (void)overlapped;
    TestHandle *h = (TestHandle *)handle;
    if (!h || h == BAD || !h->used || h->kind != 1) { test_error = 6; return 0; }
    TestNode *n = &nodes[h->node];
    size_t end = h->position + size;
    if (end > n->size) {
        unsigned char *b = (unsigned char *)realloc(n->bytes, end);
        if (!b) { test_error = 8; return 0; }
        n->bytes = b; n->size = end;
    }
    if (size) memcpy(n->bytes + h->position, buffer, size);
    h->position = end; *written = size;
    test_error = 997;
    return 1;
}
B CloseHandle(H handle) {
    TestHandle *h = (TestHandle *)handle;
    if (!h || h == BAD || !h->used) { test_error = 6; return 0; }
    h->used = 0;
    test_error = 996; /* Exposes errors captured too late, after cleanup. */
    return 1;
}
B CopyFileW(const W *source, const W *destination, B fail_if_exists) {
    char a[PATH_CAP], b[PATH_CAP]; narrow(a, source); narrow(b, destination);
    copy_calls++;
    if (path_equal(leaf(a), ".dtpackmanager")) source_marker_copies++;
    if (fail_copy_leaf && path_equal(leaf(a), fail_copy_leaf)) { test_error = 5; return 0; }
    int i = lookup(a);
    if (i < 0 || (nodes[i].attrs & (DIR | RP))) { test_error = 2; return 0; }
    if (fail_if_exists && lookup(b) >= 0) { test_error = 80; return 0; }
    if (!parent_exists(b)) { test_error = 3; return 0; }
    put_node(b, nodes[i].attrs, nodes[i].bytes, nodes[i].size);
    test_error = 997;
    return 1;
}
B MoveFileExW(const W *source, const W *destination, D flags) {
    (void)flags;
    char a[PATH_CAP], b[PATH_CAP], changed[PATH_CAP]; narrow(a, source); narrow(b, destination);
    move_calls++;
    if (lookup(a) < 0) { test_error = 2; return 0; }
    if (lookup(b) >= 0) { test_error = 183; return 0; }
    if (!parent_exists(b)) { test_error = 3; return 0; }
    size_t length = strlen(a);
    for (int i = 0; i < MAX_NODES; i++) {
        if (nodes[i].used && path_prefix(nodes[i].path, a)) {
            if (strlen(b) + strlen(nodes[i].path + length) >= sizeof(changed)) exit(2);
            snprintf(changed, sizeof(changed), "%s%s", b, nodes[i].path + length);
            snprintf(nodes[i].path, sizeof(nodes[i].path), "%s", changed);
        }
    }
    test_error = 997;
    return 1;
}
static void find_data(FD *data, int i) {
    memset(data, 0, sizeof(*data));
    data->a = nodes[i].attrs;
    data->lo = (D)nodes[i].size;
    wide(data->name, leaf(nodes[i].path), 260);
}
H FindFirstFileW(const W *pattern, FD *data) {
    char parent[PATH_CAP]; narrow(parent, pattern);
    size_t n = strlen(parent);
    if (n < 2 || strcmp(parent + n - 2, "\\*")) { test_error = 123; return BAD; }
    parent[n - 2] = 0;
    int directory = lookup(parent);
    if (directory < 0 || !(nodes[directory].attrs & DIR)) { test_error = 3; return BAD; }
    TestHandle *h = (TestHandle *)new_handle(2, directory);
    if (h == BAD) return BAD;
    size_t prefix = strlen(parent);
    for (int i = 0; i < MAX_NODES; i++) {
        if (!nodes[i].used || !path_prefix(nodes[i].path, parent)) continue;
        const char *tail = nodes[i].path + prefix;
        if (*tail == '\\' && tail[1] && !strchr(tail + 1, '\\')) h->entries[h->count++] = i;
    }
    if (!h->count) { h->used = 0; test_error = 2; return BAD; }
    find_data(data, h->entries[0]);
    test_error = 997;
    return h;
}
B FindNextFileW(H handle, FD *data) {
    TestHandle *h = (TestHandle *)handle;
    if (!h || h == BAD || !h->used || h->kind != 2) { test_error = 6; return 0; }
    if (++h->cursor == h->count) { test_error = 18; return 0; }
    find_data(data, h->entries[h->cursor]);
    test_error = 997;
    return 1;
}
B FindClose(H handle) { return CloseHandle(handle); }
D GetCurrentProcessId(void) { return 42; }
U GetTickCount64(void) { return test_tick++; }
int WideCharToMultiByte(D page, D flags, const W *in, int count,
                        char *out, int capacity, const char *fallback, B *used) {
    (void)page; (void)flags; (void)fallback; (void)used;
    int n = count;
    if (n < 0) { n = 0; do { n++; } while (in[n - 1]); }
    if (out) {
        if (n > capacity) { test_error = 122; return 0; }
        for (int i = 0; i < n; i++) out[i] = (char)in[i];
    }
    test_error = 995;
    return n;
}

static void setup(void) {
    put_node("C:", DIR, NULL, 0);
    put_node("C:\\pack", DIR, NULL, 0);
    put_node("C:\\pack\\vehicle", DIR, NULL, 0);
    put_node("C:\\profile", DIR, NULL, 0);
    put_node("C:\\profile\\mods", DIR, NULL, 0);
    put_node("C:\\profile\\.dt-pack-manager", DIR, NULL, 0);
    ml = &test_api;
}
static void payload(const char *directory, const char *version, const char *bytes) {
    char path[PATH_CAP], manifest[128];
    if (lookup(directory) < 0) put_node(directory, DIR, NULL, 0);
    snprintf(path, sizeof(path), "%s\\mod.toml", directory);
    snprintf(manifest, sizeof(manifest), "format = 2\nversion = \"%s\"\n", version);
    put_text(path, manifest);
    snprintf(path, sizeof(path), "%s\\machine.mesh", directory);
    put_text(path, bytes);
}
static void own_marker(const char *directory, const char *marker_name, const char *text) {
    char path[PATH_CAP];
    snprintf(path, sizeof(path), "%s\\%s", directory, marker_name);
    put_text(path, text);
}
static int text_equals(const char *path, const char *text) {
    int i = lookup(path);
    return i >= 0 && nodes[i].size == strlen(text) && !memcmp(nodes[i].bytes, text, nodes[i].size);
}
static int destination_current(void) {
    return current(src, L"C:\\profile\\mods\\vehicle");
}
#define CHECK_MSG(expression, message) do { if (!(expression)) { \
    fprintf(stderr, "FAIL: %s (%s:%d)\n%s", message, __FILE__, __LINE__, captured_logs); return 1; \
} } while (0)
#define CHECK(expression) CHECK_MSG((expression), #expression)

static int install_case(const char *marker_name) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "new payload");
    if (marker_name) own_marker("C:\\pack\\vehicle", marker_name, stamp);
    sync(src, mods, work, name);
    CHECK_MSG(lookup("C:\\profile\\mods\\vehicle") >= 0,
              marker_name ? "source marker prevented installation" : "unmarked source failed installation");
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "new payload"));
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\.dtpackmanager", stamp));
    CHECK(managed(L"C:\\profile\\mods\\vehicle"));
    CHECK(source_marker_copies == 0);
    CHECK(copy_calls == 2 && move_calls == 1 && reload_candidates == 1);
    CHECK(destination_current());
    sync(src, mods, work, name);
    CHECK_MSG(copy_calls == 2 && move_calls == 1, "current source was unnecessarily reinstalled");
    CHECK(reload_candidates == 2);
    CHECK(strstr(captured_logs, "current:") != NULL);
    return 0;
}
static int managed_update_case(void) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "new payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", "untrusted source marker bytes\n");
    payload("C:\\profile\\mods\\vehicle", "1.0", "old payload");
    own_marker("C:\\profile\\mods\\vehicle", ".dtpackmanager", stamp);
    sync(src, mods, work, name);
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "new payload"));
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\.dtpackmanager", stamp));
    CHECK(text_equals("C:\\profile\\.dt-pack-manager\\vehicle.previous\\machine.mesh", "old payload"));
    CHECK(copy_calls == 2 && move_calls == 2 && source_marker_copies == 0);
    CHECK(destination_current());
    sync(src, mods, work, name);
    CHECK(copy_calls == 2 && move_calls == 2);
    return 0;
}
static int unmanaged_case(int identical) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    payload("C:\\profile\\mods\\vehicle", identical ? "2.0" : "1.0", identical ? "pack payload" : "user payload");
    sync(src, mods, work, name);
    CHECK(copy_calls == 0 && move_calls == 0);
    if (identical) {
        CHECK(managed(L"C:\\profile\\mods\\vehicle"));
        CHECK(reload_candidates == 1);
    } else {
        CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "user payload"));
        CHECK(!managed(L"C:\\profile\\mods\\vehicle"));
        CHECK(reload_candidates == 0);
        CHECK(strstr(captured_logs, "unmanaged conflict") != NULL);
    }
    return 0;
}
static int source_reserved_case(const char *marker_name) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", marker_name, "external manager\n");
    put_node("C:\\profile\\.dt-pack-manager\\probe", DIR, NULL, 0);
    CHECK(!inventory(src, L"C:\\profile\\.dt-pack-manager\\probe", 1, 0));
    copy_calls = move_calls = 0;
    sync(src, mods, work, name);
    CHECK(lookup("C:\\profile\\mods\\vehicle") < 0);
    CHECK(copy_calls == 0 && move_calls == 0 && reload_candidates == 0);
    return 0;
}
static int destination_reserved_case(const char *marker_name) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    payload("C:\\profile\\mods\\vehicle", "1.0", "externally managed payload");
    own_marker("C:\\profile\\mods\\vehicle", ".dtpackmanager", stamp);
    own_marker("C:\\profile\\mods\\vehicle", marker_name, "external manager\n");
    sync(src, mods, work, name);
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "externally managed payload"));
    CHECK(copy_calls == 0 && move_calls == 0 && reload_candidates == 0);
    CHECK(strstr(captured_logs, "protected, skipped") != NULL);
    return 0;
}
static int bad_marker_case(D attrs, int in_destination) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    if (in_destination) {
        payload("C:\\profile\\mods\\vehicle", "2.0", "pack payload");
        put_node("C:\\profile\\mods\\vehicle\\.DTPACKMANAGER", attrs, NULL, 0);
        CHECK(!destination_current());
    } else {
        put_node("C:\\pack\\vehicle\\.DTPACKMANAGER", attrs, NULL, 0);
        payload("C:\\profile\\mods\\vehicle", "1.0", "installed payload");
        own_marker("C:\\profile\\mods\\vehicle", ".dtpackmanager", stamp);
        sync(src, mods, work, name);
        CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "installed payload"));
        CHECK(move_calls == 0 && reload_candidates == 0);
        CHECK(strstr(captured_logs, "staging failed") != NULL);
    }
    return 0;
}
static int exact_name_case(void) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    own_marker("C:\\pack\\vehicle", ".dtpackmanager.extra", "ordinary payload\n");
    sync(src, mods, work, name);
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\.dtpackmanager.extra", "ordinary payload\n"));
    CHECK(copy_calls == 3 && source_marker_copies == 0);
    CHECK(destination_current());
    put_text("C:\\pack\\vehicle\\.dtpackmanager.extra", "changed ordinary payload\n");
    CHECK(!destination_current());
    return 0;
}
static int copy_failure_case(void) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    payload("C:\\profile\\mods\\vehicle", "1.0", "installed payload");
    own_marker("C:\\profile\\mods\\vehicle", ".dtpackmanager", stamp);
    fail_copy_leaf = "machine.mesh";
    sync(src, mods, work, name);
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "installed payload"));
    CHECK(managed(L"C:\\profile\\mods\\vehicle"));
    CHECK(move_calls == 0 && reload_candidates == 0);
    CHECK(strstr(captured_logs, "staging copy failed (Win32 5): C:\\pack\\vehicle\\machine.mesh") != NULL);
    CHECK(strstr(captured_logs, "staging destination:") != NULL);
    CHECK(strstr(captured_logs, "staging failed") != NULL);
    return 0;
}
static int comparison_chunks_case(void) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "placeholder");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    unsigned char data[131101];
    for (size_t i = 0; i < sizeof(data); i++) data[i] = (unsigned char)(i * 29);
    put_node("C:\\pack\\vehicle\\machine.mesh", 0x20, data, sizeof(data));
    sync(src, mods, work, name);
    CHECK(destination_current());
    int i = lookup("C:\\profile\\mods\\vehicle\\machine.mesh");
    CHECK(i >= 0 && nodes[i].size == sizeof(data));
    CHECK(!memcmp(nodes[i].bytes, data, sizeof(data)));
    nodes[i].bytes[65537] ^= 1;
    CHECK(!destination_current());
    return 0;
}
static int newer_destination_case(void) {
    setup();
    payload("C:\\pack\\vehicle", "2.0", "pack payload");
    own_marker("C:\\pack\\vehicle", ".dtpackmanager", stamp);
    payload("C:\\profile\\mods\\vehicle", "3.0", "newer installed payload");
    own_marker("C:\\profile\\mods\\vehicle", ".dtpackmanager", stamp);
    sync(src, mods, work, name);
    CHECK(text_equals("C:\\profile\\mods\\vehicle\\machine.mesh", "newer installed payload"));
    CHECK(copy_calls == 0 && move_calls == 0 && reload_candidates == 0);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) { fputs("pass one test case name\n", stderr); return 2; }
    const char *c = argv[1];
    int result = 2;
    if (!strcmp(c, "source_marker_absent")) result = install_case(NULL);
    else if (!strcmp(c, "source_marker_present")) result = install_case(".dtpackmanager");
    else if (!strcmp(c, "source_marker_case_insensitive")) result = install_case(".DtPaCkMaNaGeR");
    else if (!strcmp(c, "managed_update")) result = managed_update_case();
    else if (!strcmp(c, "unmanaged_conflict")) result = unmanaged_case(0);
    else if (!strcmp(c, "identical_unmanaged_adoption")) result = unmanaged_case(1);
    else if (!strcmp(c, "source_workshop_marker")) result = source_reserved_case("workshop.toml");
    else if (!strcmp(c, "source_hidden_workshop_marker")) result = source_reserved_case(".workshop.toml");
    else if (!strcmp(c, "source_keem_marker")) result = source_reserved_case(".modloader");
    else if (!strcmp(c, "destination_workshop_marker")) result = destination_reserved_case("WORKSHOP.TOML");
    else if (!strcmp(c, "destination_keem_marker")) result = destination_reserved_case(".MODLOADER");
    else if (!strcmp(c, "source_marker_directory")) result = bad_marker_case(DIR, 0);
    else if (!strcmp(c, "source_marker_reparse")) result = bad_marker_case(RP, 0);
    else if (!strcmp(c, "destination_marker_directory")) result = bad_marker_case(DIR, 1);
    else if (!strcmp(c, "destination_marker_reparse")) result = bad_marker_case(RP, 1);
    else if (!strcmp(c, "marker_name_exact")) result = exact_name_case();
    else if (!strcmp(c, "copy_failure_preserves_destination")) result = copy_failure_case();
    else if (!strcmp(c, "comparison_across_chunks")) result = comparison_chunks_case();
    else if (!strcmp(c, "newer_destination_preserved")) result = newer_destination_case();
    else fprintf(stderr, "unknown test case: %s\n", c);
    if (!result) printf("PASS: %s\n", c);
    for (int i = 0; i < MAX_NODES; i++) free(nodes[i].bytes);
    return result;
}
