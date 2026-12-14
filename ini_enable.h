#ifndef MCM_INI_ENABLE_H
#define MCM_INI_ENABLE_H

#define MCM_INI_MAX_BYTES 65536u

/* The transform uses distinct input/output buffers; neither is NUL-terminated.
   Returns -1 for rejected input/capacity, 0 for byte-identical enabled input,
   or 1 for an update. On success, output_size is the number of output bytes.
   reason, when supplied, points to a static diagnostic string. */
int mcm_transform_extended_luau(const unsigned char *input, unsigned input_size,
    unsigned char *output, unsigned capacity, unsigned *output_size,
    const char **reason);

/* Windows x64, Kernel32 only. exe_dir is the directory containing dirttown.exe.
   Returns 1 only after verifying that the disk setting is truthy. This does not
   assert that the loader's runtime services are enabled or re-read its options.
   Existing enabled files are never rewritten. */
int mcm_ensure_extended_luau(const unsigned short *exe_dir,
    void (*log)(const char *message));

#endif
