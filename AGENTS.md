# bwl

Pure-Blood Wayland protocol and compositor library (`namespace bwl`), replacing `libwayland-server` and `wlroots` from the wire protocol up.

## Dev environment & verification

Enter the Nix devShell (provides `blood-nightly` from `sakompella/blood.nix`, `clang`, `wayland.xml`, `wayland-protocols`, `wlr-protocols`, `wayland-info`):

```sh
nix develop --accept-flake-config -c blood test
nix develop --accept-flake-config -c blood check
nix develop --accept-flake-config -c bash -lc 'blood lint *.blood'
```

Run memory-scrubbed native tests before finishing a milestone:

```sh
BLOOD_RT_SCRUB=1 BLOOD_RT_NOCACHE=1 nix develop --accept-flake-config -c blood test --engine native
```

## Architecture rules

- Keep C FFI strictly confined to OS/hardware boundaries that Blood `std` does not expose (Phase 1: `c/scm_rights.c` for `sendmsg`/`recvmsg` `SCM_RIGHTS` and `memfd_create`). Zero `libwayland-server`, zero `wlroots`, zero C callbacks into Blood.
- Expose clean Blood `service` boundaries so protocol codecs, object registries, and compositor state machines run deterministically under `std.sys.Poll.Test`, property tests, and `pkg/verify` model checking without a GPU or display.
- Use `std.SecureMap` for client-controlled IDs/keys to avoid HashDoS.
- Keep `pub` on exported items/fields and `priv` on internal helpers/fields; zero `unsafe` in `.blood` outside local FFI wrappers.
- Contract-first development: Vlad or `openai/gpt-6.3-astra` (`high` effort) authors all public contracts (structs, enums, `service`/effect boundaries) before delegating implementation and glue to auto-routed Subagents.
- No backward-compatibility shims or legacy wrappers; delete dead code directly.
