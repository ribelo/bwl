# bwl

[![CI](https://github.com/ribelo/bwl/actions/workflows/ci.yml/badge.svg)](https://github.com/ribelo/bwl/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Pure-[Blood](https://blood-lang.org/) Wayland wire protocol, XML code generator, headless `wl_shm` / `zwp_linux_dmabuf_v1` compositor, and native Wayland client library (`namespace bwl`). Zero `libwayland-server`, zero `libwayland-client`, zero `wlroots`, and zero `unsafe` in `.blood` outside a small Linux C23 FFI shim for `SCM_RIGHTS` / `memfd_create` / `pread` (`c/scm_rights.c`).

Part of the pure-Blood Wayland desktop stack: **`bwl`** -> [**`argos`**](https://github.com/ribelo/argos) (headless virtual Wayland WM for AI agents) -> [**`skybleed`**](https://github.com/ribelo/skybleed) (fast visual reflex executor + embedded PsychoScript) -> **`bleed`** (planned scrollable tiling Wayland compositor).

Status: **0.0.1 experimental**. Built and tested with Blood `0.0.23` on `x86_64` Linux (169 tests, 0 lint findings).

## Architecture & modules

| Module | Responsibility |
|---|---|
| `wire.blood` | Wayland binary wire framing (host endianness), `Fixed` 24.8 fixed-point, strings, arrays, `new_id`, and `SCM_RIGHTS` fd marshaling |
| `proto_xml.blood`, `codegen.blood`, `gen_main.blood` | Protocol XML parser and typed server/client encoder-decoder code generator |
| `proto/*.blood` | 12 generated protocol bindings (core Wayland, XDG shell, text input, viewporter, decorations, dmabuf, wlr screencopy/virtual input, ext capture) |
| `server.blood`, `transport.blood`, `object_map.blood` | Non-blocking `std.sys.Poll` `AF_UNIX` server with `SecureMap` object registries, `SO_PEERCRED` client PIDs, per-client fault isolation, and fd cleanup on disconnect |
| `surface.blood`, `seat.blood` | Pure-Blood double-buffered surface trees, subsurfaces, `xdg_toplevel`/`xdg_popup` configure handshakes, `wl_region` input regions, focus policies, XKB keymaps, `zwp_text_input_v3`, high-res wheel, and clipboard state machines (surface state machines exhaustively model-checked via `pkg/verify`; seat enter/leave pairing property-tested via `verify.property`) |
| `shm.blood`, `dmabuf.blood`, `compositor.blood` | Headless `wl_shm` + optional `zwp_linux_dmabuf_v1` v4 compositor, `pread`-based safe buffer reads, 8-wide SIMD `Argb8888`/`Xrgb8888` compositing, viewport crop/scale blitting, 60 Hz frame pacing, window-local `WindowDamaged.rects`, and app-owned clipboard reads |
| `client.blood`, `client_types.blood` | Pure-Blood `WaylandWindow` client talking directly to host compositors (`niri`, `weston`, or `bwl`) over `wl_shm` with SIMD `RGBA8 -> Xrgb8888` presentation |
| `scm.blood`, `c/scm_rights.c` | Minimal C23 FFI shim confined to `sendmsg`/`recvmsg` `SCM_RIGHTS`, `memfd_create`, and `pread` |

## Generated protocol bindings (`proto/`)

- Core & shell: `wayland`, `xdg_shell`, `xdg_decoration_v1`, `viewporter`
- Input & buffers: `text_input_v3`, `linux_dmabuf_v1` (bindings generated through v6; compositor advertises v4 feedback + `create`/`create_immed`)
- Screen capture & virtual input (client bindings used directly by `skybleed`'s native `niri` backend): `wlr_screencopy_v1`, `zwlr_virtual_pointer_manager_v1` / `zwlr_virtual_pointer_v1` (`proto/wlr_virtual_pointer_v1.blood`), `zwp_virtual_keyboard_manager_v1` (`proto/virtual_keyboard_v1.blood`), `ext_foreign_toplevel_list_v1`, `ext_image_capture_source_v1`, `ext_image_copy_capture_v1`

## What works

- **Headless compositor (`compositor.blood`):** Advertises 10 core globals (`wl_compositor`, `wl_subcompositor`, `wl_shm`, `xdg_wm_base`, `wl_seat`, `wl_data_device_manager`, `wl_output`, `zwp_text_input_manager_v3`, `wp_viewporter`, `zxdg_decoration_manager_v1`), plus `zwp_linux_dmabuf_v1` v4 whenever a non-empty `DmabufBackend` layer is wired (`DmabufBackend.Disabled` by default, or zero-GPU-dep `DmabufBackend.Linear` using `mmap` + `DMA_BUF_IOCTL_SYNC`).
- **Focus & input (`seat.blood`):** `PerClientSpoofed` (simultaneous active clients for headless agent sessions) and `SingleActive` (traditional compositor focus), US XKB keymap with Caps/Num/Scroll Lock modifiers, dynamic full-Unicode XKB keymaps up to `0x10ffff` (`xkb_keymap_with_unicode` / `Compositor.set_unicode_keymap`) for direct UTF-8 key taps without touching the clipboard, `zwp_text_input_v3`, implicit pointer grab during drags, popup/subsurface hit-testing, and `axis_source` + `axis_value120` wheel events.
- **Safe, fast rendering (`shm.blood`):** `pread`-based buffer reads (no `SIGBUS` on truncated unsealed client memfds), 8-wide SIMD blitting, window-local damage rectangles on `WindowDamaged.rects`, and 60 Hz synthetic frame callbacks.
- **Verified live clients:** `wayland-info`, `foot`, `Alacritty`, `google-chrome-stable`, LibreOffice Calc, GTK4 (`gtk4-demo`), Qt6 (`kcalc`), and `es2gears_wayland` (Mesa EGL dmabuf @ ~62 FPS on AMD `renderD128`).

## Known limitations

- Built-in `DmabufBackend.Linear` supports `DRM_FORMAT_MOD_LINEAR` (`ARGB8888`, `XRGB8888`, `ABGR8888`, `XBGR8888`) via `mmap` + `DMA_BUF_IOCTL_SYNC` (zero GPU C library dependencies; tested on Mesa/AMD `renderD128`). Tiled/compressed GPU modifiers (e.g. NVIDIA) require plugging an external EGL/GLES readback layer into `DmabufBackend` plus `wp_linux_drm_syncobj_v1`. No DRM/KMS output backend yet.
- Minimal built-in US XKB keymap (`MINIMAL_XKB_KEYMAP`), no server-side repeat timer, no drag-and-drop (`wl_data_device.start_drag` cancels immediately), no touch or tablet input.
- No `wp_fractional_scale_v1` yet.
- Linux `x86_64` only (`c/scm_rights.c` targets Linux 64-bit syscalls/ABI).

## Using `bwl` as a Blood dependency

Add `bwl` to your `package.blood` (only requires `libc` via `c/scm_rights.c` — zero `libwayland`, `wlroots`, or GPU libraries):

```blood
deps: [
    Dep {
        name: "bwl",
        source: .Git { url: "https://github.com/ribelo/bwl", branch: "main" },
        allow_ffi: true,
        caps: [.Clock, .Env, .Fs, .Net, .Random, .Stdio],
    }
]
```

## Development & verification

With Blood `0.0.23` and `clang` on `PATH`:

```sh
blood pkg fetch
blood check
blood test
blood lint
```

Or inside the Nix devShell (provides Blood `0.0.23`, `clang`, `wayland-protocols`, `wlr-protocols`, `wayland-utils`, and `foot`):

```sh
nix develop --accept-flake-config -c blood pkg fetch
nix develop --accept-flake-config -c blood check
nix develop --accept-flake-config -c blood test
nix develop --accept-flake-config -c blood lint
```

Run memory-scrubbed native tests:

```sh
BLOOD_RT_SCRUB=1 BLOOD_RT_NOCACHE=1 nix develop --accept-flake-config -c bash -euo pipefail -c '
  mapfile -t native_tests < <(blood test --list | sed -n "s/ (depth .* native$//p")
  blood test --engine native "${native_tests[@]}"
'
```

## Contributing

Pull requests are welcome — especially for `DmabufBackend` GPU/EGL readback (NVIDIA/tiled modifiers + `wp_linux_drm_syncobj_v1`), DRM/KMS output support, `wp_fractional_scale_v1`, additional Wayland protocols, and non-`x86_64` Linux/BSD ports. Run `blood check`, `blood test`, scrubbed native tests, and `blood lint` before opening a PR.

## License

MIT. See [LICENSE](LICENSE).
