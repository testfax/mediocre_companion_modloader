#ifndef MCM_RUNTIME_LUAU_H
#define MCM_RUNTIME_LUAU_H

/* Original Keem 4.0.1 only. No loader file, instruction, or data patching.
   Private initialization is performed by calling validated loader functions.
   The loader owns every C++ object passed to those functions. */
typedef void (*mcm_runtime_log_fn)(const char *message);

enum {
    MCM_LUAU_UNAVAILABLE = -1,
    MCM_LUAU_ALREADY_ACTIVE = 0,
    MCM_LUAU_PREPARED = 1,
    MCM_LUAU_ACTIVATED = 1
};

/* Run once on the companion's worker, outside DllMain.
   Checks the actual module path, exact file SHA-256, loaded code/unwind data,
   public API address, and private bindings. Does not change the INI or invoke
   private functions. Returns 1 when activation is prepared, 0 when the complete
   Lua bridge is already active, or -1 when unavailable. Calls are not retried
   after a validation failure. loader_path is a NUL-terminated UTF-16 path. */
int mcm_prepare_luau(void *loader, const void *api,
                     const unsigned short *loader_path,
                     mcm_runtime_log_fn log);

/* Run on the game's idle main-menu thread, after the INI updater succeeded and
   before native synchronization/reload or entering a site. hooks_ready must
   mean both tick and frame subscriptions were accepted. The companion manifest
   must request those events before Keem starts loading plugins.
   Returns 1 newly activated, 0 already active, or -1 unavailable/failed.
   Marks the attempt before private calls and never retries partial activation.
   Windows SEH catches unexpected faults in the call block. Unknown loaders and
   a previously failed enabled Lua service are refused. */
int mcm_activate_luau(const void *api, int hooks_ready,
                      mcm_runtime_log_fn log);

#endif
