# bwl

Pure-[Blood](https://blood-lang.org/) Wayland wire protocol, code generator, headless `wl_shm` compositor, and native Wayland client library (`namespace bwl`). Zero `libwayland-server`, zero `libwayland-client`, zero `wlroots`, and zero `unsafe` in `.blood` outside a small Linux C23 FFI shim for `SCM_RIGHTS` / `memfd_create` / `pread` (`c/scm_rights.c`).

Status: **0.0.1 experimental**. Built and tested with Blood `0.0.23` on x86_64 Linux.

## What works

- **Wayland binary wire codec (`wire.blood`):** Big/little-endian host framing, `Fixed` 24.8 fixed-point, strings, arrays, `new_id`, and `SCM_RIGHTS` fd marshaling.
- **Protocol XML codegen (`proto_xml.blood`, `codegen.blood`):** Generates typed server and client encoders/decoders directly from official `.xml` specs (`proto/wayland.blood`, `proto/xdg_shell.blood`, `proto/text_input_v3.blood`, `proto/viewporter.blood`, `proto/xdg_decoration_v1.blood`, `proto/linux_dmabuf_v1.blood`).
- **Multi-client `AF_UNIX` server (`server.blood`, `transport.blood`, `object_map.blood`):** Non-blocking `std.sys.Poll` server with `SecureMap` object registries, `SO_PEERCRED` client PIDs, per-client fault isolation, and fd leak cleanup on disconnect.
- **Pure-Blood state machines (`surface.blood`, `seat.blood`):** Double-buffered surface trees, synchronized/desynchronized subsurfaces, `xdg_toplevel` and `xdg_popup` configure handshakes (with tiled states), double-buffered `wl_region` input regions, `buffer_scale` and `wp_viewport` surface sizing, `PerClientSpoofed` and `SingleActive` focus policies, US XKB keymap with punctuation/keypad/aliases, `zwp_text_input_v3`, high-resolution `wl_pointer` wheel events (`axis_source` + `axis_value120`), and clipboard offers. Exhaustively verified with Blood's `pkg/verify` model checker.
- **Headless `wl_shm` + optional `zwp_linux_dmabuf_v1` v4 compositor (`compositor.blood`, `shm.blood`, `dmabuf.blood`):** Advertises 10 core Wayland globals (`wl_compositor`, `wl_subcompositor`, `wl_shm`, `xdg_wm_base`, `wl_seat`, `wl_data_device_manager`, `wl_output`, `zwp_text_input_manager_v3`, `wp_viewporter`, `zxdg_decoration_manager_v1`), plus `zwp_linux_dmabuf_v1` v4 (feedback tables + `create`/`create_immed`) whenever a non-empty `DmabufBackend` layer is wired (`DmabufBackend.Disabled` by default, or zero-GPU-dep `DmabufBackend.Linear` using `mmap` + `DMA_BUF_IOCTL_SYNC` on Mesa/AMD render nodes). Single-`pread` safe buffer reads (no `SIGBUS` on truncated unsealed client memfds), 8-wide SIMD `Argb8888`/`Xrgb8888` compositing plus crop-and-scale viewport blitting, 60 Hz frame callback pacing, implicit pointer grab during drags, popup/subsurface hit-testing, `close_window`/`resize_window`, and app-owned clipboard reads (`wl_data_source.send`). Verified live against `wayland-info`, `foot`, `Alacritty`, `google-chrome-stable`, GTK4, Qt6, and `es2gears_wayland` (Mesa EGL dmabuf @ ~62 FPS on AMD `renderD128`).
- **Native Wayland client (`client.blood`):** Pure-Blood `WaylandWindow` client talking directly to host Wayland compositors (`niri`, `weston`, or `bwl` itself) over `wl_shm`, with keyboard/pointer/resize/close events and SIMD `RGBA8 -> Xrgb8888` presentation.

## Known limitations

- Built-in `DmabufBackend.Linear` supports `DRM_FORMAT_MOD_LINEAR` (`ARGB8888`, `XRGB8888`, `ABGR8888`, `XBGR8888`) via `mmap` + `DMA_BUF_IOCTL_SYNC` (zero GPU C library dependencies; tested on Mesa/AMD `renderD128`). Tiled/compressed GPU modifiers (e.g. NVIDIA) require plugging an external EGL/GLES readback layer into `DmabufBackend` plus `wp_linux_drm_syncobj_v1`. No DRM/KMS output backend yet.
- Minimal built-in US XKB keymap (`MINIMAL_XKB_KEYMAP`), no server-side repeat timer, no drag-and-drop (`wl_data_device.start_drag` cancels immediately), no touch or tablet input.
- No `wp_fractional_scale_v1` yet.
- Linux x86_64 only (`c/scm_rights.c` targets Linux 64-bit syscalls/ABI).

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

With Blood `0.0.23` and `clang` on PATH (no Nix required):

```sh
blood check
blood test
blood lint
```

Or inside the Nix devShell (provides Blood `0.0.23`, `clang`, `wayland-protocols`, `wayland-utils`, and `foot`):

```sh
nix develop --accept-flake-config -c blood check
nix develop --accept-flake-config -c blood test
nix develop --accept-flake-config -c blood lint
```

Run memory-scrubbed native tests:

```sh
BLOOD_RT_SCRUB=1 BLOOD_RT_NOCACHE=1 nix develop --accept-flake-config -c blood test --engine native
```

## License

MIT. See [LICENSE](LICENSE).
