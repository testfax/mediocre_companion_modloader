# Extended Luau activation: implementation notes

This describes source and binary analysis, not an executed game test.

## Why changing the INI is insufficient

The original loader reads feature options synchronously before mod discovery and before it loads native plugin DLLs. A companion loaded through that mechanism is too late to affect that original read. Writing `extended luau = true` alone therefore does not initialize the service in that process.

Relevant primary source is Keem Mod Loader v4.0.1, commit `e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6`:

- [Startup order and plugin loading](https://github.com/veilednet/DirtTownModLoader/blob/e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6/src/loader.cpp)
- [Option parsing](https://github.com/veilednet/DirtTownModLoader/blob/e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6/src/mod_config.cpp)
- [API publication, services, subscriptions, and HookCall](https://github.com/veilednet/DirtTownModLoader/blob/e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6/src/ml_api.cpp)
- [Luau initialization and sandbox integration](https://github.com/veilednet/DirtTownModLoader/blob/e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6/src/luau_bridge.cpp)
- [Delivery initialization](https://github.com/veilednet/DirtTownModLoader/blob/e86a08bc97ba8fbb9ec2be38cedeef2c07ecf7e6/src/kit_bring.cpp)

## Supported binary

The runtime activation module accepts only the original release DLL with these identities:

| Item | Verified value |
| --- | --- |
| File bytes | 1,253,376 |
| File SHA-256 | `b5da5abb61960d9dfe9a087bc6b225b9198847c0bb45df249fceb285435c2546` |
| Loaded image bytes | 1,413,120 |
| `.text` RVA / bytes | `0x1000` / 959,500 |
| `.text` SHA-256 | `fac786d5d83dfed1644375f2347eb9bd3f9bc54d753e81bff18dd67b57e01b01` |
| `.pdata` RVA / bytes | `0x14b000` / 42,372 |
| `.pdata` SHA-256 | `47dc563058c1aff6fd32bb82bc3a968f89a56482b8df71b37dd20ec1d9141c00` |

The original executable section has no base relocations, so its mapped hash remains comparable after ASLR. Validation also checks PE metadata, original instruction sequences and call targets, unwind-function boundaries, module paths, API version/address, and readable or executable memory ranges. Private calls are refused for unknown binaries. Mutable loader state is not hashed.

## Normal calls, no loader patch

After the main-menu task safely enables the on-disk setting:

1. Call `cfg::ReadOptions` at loader RVA `0x41620`, passing the loader's existing `std::filesystem::path` object at `0x126050`.
2. Check that the loader read Luau as enabled and that the spawner/developer flags did not change during the operation.
3. If startup had all three features disabled, call `kit::bring::InitLight` at `0x29110` with the loader's game pointer, game ID, and logger at `0xAD00`. Require its Boolean success result.
4. Call `ml::StartServices` at `0x3B0D0`. Its own code initializes the bridge and publishes its Lua API.
5. Require the API's Lua pointer and the saved sandbox-hook pointer at `0x13F008` to be non-null, with the relevant memory and function pointers accessible.

The original loader owns the filesystem-path object and all initializer allocations. No foreign C++ object is constructed or freed across the boundary. The delivery initializer's result uses the correct C `_Bool` ABI.

No loader bytes or globals are written manually. The called functions update their own state normally. The companion does not call `ml::Init`, `kit::PatchGame`, or `PatchLight` again; these would reset or duplicate broader startup integration.

An already complete Lua bridge bypasses initialization. A non-null partial bridge, or an enabled flag with failed initialization, prevents another attempt. The attempt is recorded before private calls. Windows structured exception handling encloses validation and initialization, and a failed attempt is never repeated in that process. Failure is reported; it is not treated as a successful activation.

## Main-menu scheduling and native scripts

The manifest requests `tick` and `frame` so the ordinary loader startup installs the shared integration used by Luau. The worker checks subscriptions and validates bindings outside the Windows loader lock. It queues a one-time task in the validated main-menu renderer hook. That task runs before calling the original renderer.

The two supplied game builds use a 64-byte native menu result. Its empty state has zero payloads, an empty inline string at offset `0x28`, a pointer to that same inline storage at `0x18`, length zero at `0x20`, and trailing zero at `0x38`. The Reload branch changes only the first action field to `0x14`. The companion validates complete original constructor and caller move/destruction sequences plus the output-register and return instructions before using this layout. It constructs that empty result and returns Reload once, before a player action can be generated. Zeroing the object without its self-referential string pointer would be invalid; the implementation and tests check the pointer explicitly.

The renderer's skipped GUI and menu-view updates run on its next invocation. Static review found no wrapper scope or resource acquisition requiring that one renderer invocation before Reload; the Reload dispatcher consumes no payload fields. If the extra return-layout validation fails, the base hook remains usable and the original idle-only Reload fallback is retained. That fallback cannot guarantee reindexing before an immediate world-start action.

Static analysis of the supplied Steam build 27366926 shows lazy native script-state creation: the shared script-execution gate at game RVA `0x3DC100` creates a state only on its first execution; its constructor at `0x3DB640` reaches the sandbox setup through `0x3C6970`. This supports attempting initialization at the main menu before those scripts first execute. It does not establish that Reload reconstructs every already-existing Lua VM. That behavior was not assumed or tested.

This also cannot make a normally loaded plugin run before Keem's startup or before every other DLL. Other DLLs may already have initialized. The design targets the same-launch native vehicle/script workflow, with the companion installed before launching the game. A generated player menu action is never discarded: the startup barrier returns before the renderer generates one, and the fallback requires an idle result.

## Future updates

The game menu resolver is pattern based and can tolerate address shifts while its signatures and ABI remain valid. Private loader activation is a separate compatibility constraint: a changed loader binary requires inspection and new validated bindings. If Luau is already exposed by a compatible loader, no private activation is necessary. Unsupported cases retain ordinary file synchronization when possible and report the missing capability explicitly.
