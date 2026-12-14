#include "ini_enable.h"

/* No C runtime dependencies: this module also builds with -ffreestanding. */
static int space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static unsigned char lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static int key_matches(const unsigned char *s, unsigned begin, unsigned end) {
    static const char wanted[] = "extended luau";
    unsigned n = 0;
    while (begin < end && space(s[begin])) ++begin;
    while (end > begin && space(s[end - 1])) --end;
    for (; begin < end; ++begin) {
        unsigned char c = s[begin];
        if (c == ' ' || c == '\t' || c == '_') {
            if (!n || wanted[n - 1] == ' ') continue;
            c = ' ';
        } else c = lower(c);
        if (n == sizeof(wanted) - 1 || c != (unsigned char)wanted[n]) return 0;
        ++n;
    }
    return n == sizeof(wanted) - 1;
}

static int value_is(const unsigned char *s, unsigned begin, unsigned end, const char *word) {
    unsigned i = 0;
    while (begin < end && word[i] && lower(s[begin]) == (unsigned char)word[i]) { ++begin; ++i; }
    return begin == end && !word[i];
}

static int enabled(const unsigned char *s, unsigned begin, unsigned end) {
    return value_is(s, begin, end, "true") || value_is(s, begin, end, "yes") ||
        value_is(s, begin, end, "on") || value_is(s, begin, end, "1");
}

static int valid_utf8(const unsigned char *s, unsigned n) {
    unsigned i = 0;
    while (i < n) {
        unsigned c = s[i++], remain, value, minimum;
        if (!c) return 0; /* Also rejects UTF-16/32 and embedded NUL bytes. */
        if (c < 0x80) continue;
        if (c >= 0xc2 && c <= 0xdf) { remain = 1; value = c & 31; minimum = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { remain = 2; value = c & 15; minimum = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { remain = 3; value = c & 7; minimum = 0x10000; }
        else return 0;
        if (remain > n - i) return 0;
        while (remain--) {
            unsigned next = s[i++];
            if ((next & 0xc0) != 0x80) return 0;
            value = (value << 6) | (next & 63);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return 0;
    }
    return 1;
}

static int lines_fit(const unsigned char *s, unsigned n) {
    unsigned width = 0, i;
    for (i = 0; i < n; ++i) {
        if (++width > 1023) return 0; /* Keem uses fgets(line, 1024, file). */
        if (s[i] == '\n') width = 0;
    }
    return 1;
}

static void copy_bytes(unsigned char *dst, const unsigned char *src, unsigned n) {
    unsigned i;
    for (i = 0; i < n; ++i) dst[i] = src[i];
}

static int reject(const char **reason, const char *message) {
    if (reason) *reason = message;
    return -1;
}

int mcm_transform_extended_luau(const unsigned char *input, unsigned input_size,
    unsigned char *output, unsigned capacity, unsigned *output_size, const char **reason) {
    unsigned bom, start, value_start = 0, value_end = 0, first_newline = input_size;
    unsigned needed, position, eol_size, i;
    int found = 0, on = 0, add_separator = 0;
    const char *eol;
    static const unsigned char new_setting[] = "extended luau = true";
    if (output_size) *output_size = 0;
    if (reason) *reason = "invalid arguments";
    if (!output_size || !output || (!input && input_size)) return -1;
    if (input_size > MCM_INI_MAX_BYTES) return reject(reason, "config exceeds the 64 KiB limit");
    if (!valid_utf8(input, input_size)) return reject(reason, "config is not supported UTF-8/ASCII text");
    if (!lines_fit(input, input_size)) return reject(reason, "a config line exceeds Keem's 1023-byte parser limit");
    bom = input_size >= 3 && input[0] == 0xef && input[1] == 0xbb && input[2] == 0xbf ? 3u : 0u;
    start = bom;
    while (start < input_size) {
        unsigned next = start, begin = start, end, eq, limit;
        while (next < input_size && input[next] != '\n') ++next;
        if (next < input_size) {
            if (first_newline == input_size) first_newline = next;
            ++next;
        }
        end = next;
        while (begin < end && space(input[begin])) ++begin;
        while (end > begin && space(input[end - 1])) --end;
        if (begin < end && input[begin] != '#' && input[begin] != ';' && input[begin] != '[') {
            eq = begin;
            while (eq < end && input[eq] != '=') ++eq;
            if (eq > begin && eq < end && key_matches(input, begin, eq)) {
                limit = eq + 1;
                while (limit < end && input[limit] != '#') ++limit;
                value_start = eq + 1;
                while (value_start < limit && space(input[value_start])) ++value_start;
                value_end = limit;
                while (value_end > value_start && space(input[value_end - 1])) --value_end;
                found = 1;
                on = enabled(input, value_start, value_end); /* Last active duplicate wins. */
            }
        }
        start = next;
    }
    if (on) {
        if (capacity < input_size) return reject(reason, "output buffer is too small");
        copy_bytes(output, input, input_size);
        *output_size = input_size;
        if (reason) *reason = "already enabled";
        return 0;
    }

    eol = first_newline == input_size || (first_newline && input[first_newline - 1] == '\r') ? "\r\n" : "\n";
    eol_size = eol[0] == '\r' ? 2u : 1u;
    if (found) needed = input_size - (value_end - value_start) + 4;
    else {
        add_separator = input_size > bom && input[input_size - 1] != '\n';
        needed = input_size + (add_separator ? eol_size : 0) + (unsigned)sizeof(new_setting) - 1 + eol_size;
    }
    if (needed > MCM_INI_MAX_BYTES) return reject(reason, "updated config would exceed the 64 KiB limit");
    if (capacity < needed) return reject(reason, "output buffer is too small");
    if (found) {
        copy_bytes(output, input, value_start);
        copy_bytes(output + value_start, (const unsigned char *)"true", 4);
        copy_bytes(output + value_start + 4, input + value_end, input_size - value_end);
    } else {
        copy_bytes(output, input, input_size);
        position = input_size;
        if (add_separator) for (i = 0; i < eol_size; ++i) output[position++] = (unsigned char)eol[i];
        copy_bytes(output + position, new_setting, (unsigned)sizeof(new_setting) - 1);
        position += (unsigned)sizeof(new_setting) - 1;
        for (i = 0; i < eol_size; ++i) output[position++] = (unsigned char)eol[i];
    }
    if (!lines_fit(output, needed)) return reject(reason, "updated config would exceed Keem's parser limit");
    *output_size = needed;
    if (reason) *reason = "enabled";
    return 1;
}

#ifdef _WIN32
typedef void *McmHandle;
typedef unsigned long McmDword;
typedef unsigned long long McmU64;
typedef unsigned short McmWide;
typedef struct { McmDword low, high; } McmFileTime;
typedef struct {
    McmDword attributes;
    McmFileTime created, accessed, written;
    McmDword volume, size_high, size_low, links, index_high, index_low;
} McmFileInfo;
#define IMPORT __declspec(dllimport)
#define BAD_HANDLE ((McmHandle)(long long)-1)
#define PATH_UNITS 2048u
IMPORT McmHandle GetProcessHeap(void);
IMPORT void *HeapAlloc(McmHandle, McmDword, McmU64);
IMPORT int HeapFree(McmHandle, McmDword, void *);
IMPORT McmDword GetFileAttributesW(const McmWide *);
IMPORT int CreateDirectoryW(const McmWide *, void *);
IMPORT McmHandle CreateFileW(const McmWide *, McmDword, McmDword, void *, McmDword, McmDword, McmHandle);
IMPORT int GetFileInformationByHandle(McmHandle, McmFileInfo *);
IMPORT int ReadFile(McmHandle, void *, McmDword, McmDword *, void *);
IMPORT int WriteFile(McmHandle, const void *, McmDword, McmDword *, void *);
IMPORT int FlushFileBuffers(McmHandle);
IMPORT int SetFilePointerEx(McmHandle, long long, long long *, McmDword);
IMPORT int CloseHandle(McmHandle);
IMPORT int ReplaceFileW(const McmWide *, const McmWide *, const McmWide *, McmDword, void *, void *);
IMPORT int MoveFileExW(const McmWide *, const McmWide *, McmDword);
IMPORT int DeleteFileW(const McmWide *);
IMPORT McmDword GetCurrentProcessId(void);
IMPORT McmU64 GetTickCount64(void);
IMPORT McmDword GetLastError(void);

typedef struct {
    McmWide directory[PATH_UNITS], path[PATH_UNITS], temporary[PATH_UNITS];
    unsigned char input[MCM_INI_MAX_BYTES], output[MCM_INI_MAX_BYTES], check[4096];
} McmWork;

static unsigned append_ascii(char *out, unsigned used, unsigned cap, const char *text) {
    while (*text && used + 1 < cap) out[used++] = *text++;
    out[used] = 0;
    return used;
}

static void failure(void (*log)(const char *), const char *detail, McmDword error) {
    char message[320], digits[12];
    unsigned n = 0, count = 0;
    if (!log) return;
    n = append_ascii(message, n, sizeof(message), "extended luau config: ");
    n = append_ascii(message, n, sizeof(message), detail);
    if (error) {
        n = append_ascii(message, n, sizeof(message), " (Windows error ");
        do { digits[count++] = (char)('0' + error % 10); error /= 10; } while (error);
        while (count && n + 1 < sizeof(message)) message[n++] = digits[--count];
        n = append_ascii(message, n, sizeof(message), ")");
    }
    append_ascii(message, n, sizeof(message), "; disk setting was not verified enabled");
    log(message);
}

static int join_path(McmWide *out, const McmWide *base, const char *tail) {
    unsigned n = 0;
    if (!base || !base[0]) return 0;
    while (base[n] && n + 1 < PATH_UNITS) { out[n] = base[n]; ++n; }
    if (base[n]) return 0;
    if (out[n - 1] != '\\' && out[n - 1] != '/') {
        if (n + 1 >= PATH_UNITS) return 0;
        out[n++] = '\\';
    }
    while (*tail && n + 1 < PATH_UNITS) out[n++] = (unsigned char)*tail++;
    if (*tail) return 0;
    out[n] = 0;
    return 1;
}

static int wide_number(McmWide *out, McmU64 value) {
    unsigned n = 0, count = 0;
    McmWide digits[24];
    while (n < PATH_UNITS && out[n]) ++n;
    do { digits[count++] = (McmWide)('0' + value % 10); value /= 10; } while (value);
    if (n + count + 2 > PATH_UNITS) return 0;
    while (count) out[n++] = digits[--count];
    out[n++] = '.';
    out[n] = 0;
    return 1;
}

static int regular_info(McmHandle handle, McmFileInfo *info, McmDword *error) {
    if (!GetFileInformationByHandle(handle, info)) { *error = GetLastError(); return 0; }
    if (info->attributes & (16u | 1024u)) { *error = 5; return 0; }
    if (info->size_high || info->size_low > MCM_INI_MAX_BYTES) { *error = 223; return 0; }
    return 1;
}

static McmHandle open_config(const McmWide *path) {
    /* Read access, share read/delete (not writes), OPEN_EXISTING, open reparse
       point itself so it can be refused rather than following a link. */
    return CreateFileW(path, 0x80000000u, 5, 0, 3, 0x08200000u, 0);
}

static int read_all(McmHandle handle, unsigned char *out, unsigned size, McmDword *error) {
    unsigned done = 0;
    while (done < size) {
        McmDword count = 0;
        if (!ReadFile(handle, out + done, size - done, &count, 0)) { *error = GetLastError(); return 0; }
        if (!count) { *error = 38; return 0; }
        done += count;
    }
    return 1;
}

static int matches_file(McmHandle handle, const unsigned char *text, unsigned size,
    unsigned char *scratch, McmDword *error) {
    unsigned done = 0;
    while (done < size) {
        McmDword count = 0;
        unsigned i, wanted = size - done > 4096 ? 4096 : size - done;
        if (!ReadFile(handle, scratch, wanted, &count, 0)) { *error = GetLastError(); return 0; }
        if (!count) { *error = 38; return 0; }
        for (i = 0; i < count; ++i) if (scratch[i] != text[done + i]) { *error = 23; return 0; }
        done += count;
    }
    return 1;
}

int mcm_ensure_extended_luau(const unsigned short *exe_dir, void (*log)(const char *)) {
    McmHandle heap = GetProcessHeap(), original = BAD_HANDLE, stage = BAD_HANDLE, current = BAD_HANDLE;
    McmWork *work;
    McmFileInfo source_info, current_info;
    McmDword attributes, error = 0;
    unsigned input_size = 0, output_size = 0, attempt, done;
    int existed = 0, stage_owned = 0, result = 0, change;
    const char *reason = 0;
    McmU64 tick;
    if (!heap) { failure(log, "process heap is unavailable", GetLastError()); return 0; }
    work = (McmWork *)HeapAlloc(heap, 8, sizeof(McmWork));
    if (!work) { failure(log, "cannot allocate config buffer", 0); return 0; }
    if (!join_path(work->directory, exe_dir, "mod_configs") || !join_path(work->path, work->directory, "mod_loader.ini")) {
        failure(log, "config path is empty or too long", 0); goto done;
    }
    attributes = GetFileAttributesW(work->directory);
    if (attributes == 0xffffffffu) {
        error = GetLastError();
        if (error != 2 && error != 3) { failure(log, "cannot inspect mod_configs", error); goto done; }
        if (!CreateDirectoryW(work->directory, 0) && GetLastError() != 183) {
            failure(log, "cannot create mod_configs", GetLastError()); goto done;
        }
        attributes = GetFileAttributesW(work->directory);
    }
    if (attributes == 0xffffffffu || !(attributes & 16u) || (attributes & 1024u)) {
        failure(log, "mod_configs is not a regular directory", 0); goto done;
    }
    original = open_config(work->path);
    if (original == BAD_HANDLE) {
        error = GetLastError();
        if (error != 2) { failure(log, "cannot safely open mod_loader.ini", error); goto done; }
    } else {
        existed = 1;
        if (!regular_info(original, &source_info, &error)) { failure(log, "cannot safely read mod_loader.ini", error); goto done; }
        input_size = source_info.size_low;
        if (!read_all(original, work->input, input_size, &error)) { failure(log, "cannot read complete mod_loader.ini", error); goto done; }
    }
    change = mcm_transform_extended_luau(work->input, input_size, work->output,
        MCM_INI_MAX_BYTES, &output_size, &reason);
    if (change < 0) { failure(log, reason, 0); goto done; }
    if (!change) {
        if (log) log("extended luau config: already enabled; file left unchanged");
        result = 1; goto done;
    }
    if (existed && (source_info.attributes & 1u)) { failure(log, "mod_loader.ini is read-only", 5); goto done; }

    tick = GetTickCount64();
    for (attempt = 0; attempt < 16; ++attempt) {
        unsigned n = 0;
        if (!join_path(work->temporary, work->directory, "mod_loader.ini.mcm.") ||
            !wide_number(work->temporary, GetCurrentProcessId()) || !wide_number(work->temporary, tick) ||
            !wide_number(work->temporary, attempt)) { failure(log, "temporary path is too long", 0); goto done; }
        while (work->temporary[n]) ++n;
        if (n + 4 >= PATH_UNITS) { failure(log, "temporary path is too long", 0); goto done; }
        work->temporary[n++] = 't'; work->temporary[n++] = 'm'; work->temporary[n++] = 'p'; work->temporary[n] = 0;
        stage = CreateFileW(work->temporary, 0xc0000000u, 0, 0, 1, 0x80, 0);
        if (stage != BAD_HANDLE) { stage_owned = 1; break; }
        error = GetLastError();
        if (error != 80 && error != 183) { failure(log, "cannot create temporary config", error); goto done; }
    }
    if (stage == BAD_HANDLE) { failure(log, "cannot reserve a temporary config name", error); goto done; }
    done = 0;
    while (done < output_size) {
        McmDword count = 0;
        if (!WriteFile(stage, work->output + done, output_size - done, &count, 0)) {
            failure(log, "cannot write temporary config", GetLastError()); goto done;
        }
        if (!count) { failure(log, "temporary config write made no progress", 29); goto done; }
        done += count;
    }
    if (!FlushFileBuffers(stage) || !SetFilePointerEx(stage, 0, 0, 0)) {
        failure(log, "cannot flush and verify temporary config", GetLastError()); goto done;
    }
    if (!matches_file(stage, work->output, output_size, work->check, &error)) {
        failure(log, "temporary config verification failed", error); goto done;
    }
    CloseHandle(stage); stage = BAD_HANDLE;
    if (existed) {
        current = open_config(work->path);
        if (current == BAD_HANDLE) error = GetLastError();
        if (current == BAD_HANDLE || !regular_info(current, &current_info, &error) ||
            current_info.volume != source_info.volume || current_info.index_high != source_info.index_high ||
            current_info.index_low != source_info.index_low || current_info.size_low != input_size ||
            !matches_file(current, work->input, input_size, work->check, &error)) {
            failure(log, "mod_loader.ini changed or became inaccessible; update skipped", error); goto done;
        }
        CloseHandle(current); current = BAD_HANDLE;
        if (!ReplaceFileW(work->path, work->temporary, 0, 0, 0, 0)) {
            failure(log, "cannot replace mod_loader.ini", GetLastError()); goto done;
        }
    } else if (!MoveFileExW(work->temporary, work->path, 8)) {
        /* No REPLACE_EXISTING: a newly appeared config must not be overwritten. */
        failure(log, "cannot install new mod_loader.ini", GetLastError()); goto done;
    }
    stage_owned = 0;
    current = open_config(work->path);
    if (current == BAD_HANDLE) error = GetLastError();
    if (current == BAD_HANDLE || !regular_info(current, &current_info, &error) ||
        current_info.size_low != output_size || !matches_file(current, work->output, output_size, work->check, &error)) {
        failure(log, "config replacement completed but final verification failed", error); goto done;
    }
    if (log) log("extended luau config: saved and verified extended luau = true");
    result = 1;
done:
    if (current != BAD_HANDLE) CloseHandle(current);
    if (stage != BAD_HANDLE) CloseHandle(stage);
    if (original != BAD_HANDLE) CloseHandle(original);
    if (stage_owned) DeleteFileW(work->temporary);
    HeapFree(heap, 0, work);
    return result;
}
#endif
