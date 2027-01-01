# bwl

[![CI](https://github.com/ribelo/bwl/actions/workflows/ci.yml/badge.svg)](https://github.com/ribelo/bwl/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Pure-[Blood](https://blood-lang.org/) Wayland wire protocol, XML code generator, multi-World `wl_shm` / `zwp_linux_dmabuf_v1` compositor library, and native Wayland client library (`namespace bwl`). Zero `libwayland-server`, zero `libwayland-client`, zero `wlroots`, and zero `unsafe` in `.blood` outside a small Linux C23 FFI shim for `SCM_RIGHTS` / `memfd_create` / `pread` (`c/scm_rights.c`).

Status: **0.1.0**. Built and tested with Blood `0.0.30` (`c28f09053cb2fdabfd3bd6ee6aa8222ad3614309`) on `x86_64` Linux (**445** uncached tests, all passing under `BLOOD_RT_SCRUB=1 BLOOD_RT_NOCACHE=1`, **0** lint findings, **43** deterministically generated protocol modules in `proto/` — see `proto/PROVENANCE.md`).

## Slow-Client Transport Benchmark ([`docs/transport-benchmarks.md`](docs/transport-benchmarks.md))

Measured on real `AF_UNIX` sockets with **52,428 queued events** (~1 MiB backlog behind a slow client; Ryzen 9 9950X, Blood `0.0.26`, contiguous TX coalescing Waves 1 & 2, rows 34 & 37):

| Metric (`52,428` queued events) | Before | After |
|---|---:|---:|
| First flush, `send` calls | `279` | **`1`** |
| First flush, bytes accepted | `5,560 B` | **`219,264 B`** |
| Remaining drain `send` calls (over `257` turns) | `52,404` | **`206`** |

Coalescing copies adjacent writer bytes into the TX queue while still preserving `SCM_RIGHTS` file descriptor boundaries; see the [full benchmark suite and methodology](docs/transport-benchmarks.md).

## Pure-Blood Wayland Stack

| Layer | Project | Role | Status |
|---|---|---|---|
| Protocol & compositor core | **`bwl`** | Pure-Blood Wayland wire codec, 43 protocol bindings, multi-World compositor & client library | Public (`0.1.0`) |
| Headless agent WM | [**`argos`**](https://github.com/ribelo/argos) | Headless window-centric virtual Wayland WM ("tmux for Wayland desktops") + Agent-WM v1 MCP | Public (`0.0.2`) |
| Visual reflex executor | [**`skybleed`**](https://github.com/ribelo/skybleed) | God-mode MCP & CLI desktop reflex runner + embedded PsychoScript VM over `argos`, `niri`, and `pnyx` | Public (`0.2.0`) |
| Full desktop compositor | [**`pnyx`**](https://github.com/ribelo/pnyx) | Scrollable tiling Wayland compositor built on `bwl` with isolated Agent Worlds and concurrent seats | Public (`0.0.1-dev`) |

## Quickstart

Add `bwl` to `package.blood` (links only `libc` via `c/scm_rights.c`, zero `libwayland` or GPU libraries):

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

Minimal headless compositor loop accepting clients on a dedicated `WAYLAND_DISPLAY` socket:

```blood
let poller = std.sys.Poll.open()?
let c = bwl.Compositor.new(bwl.CompositorConfig {
    socket_dir: runtime_dir,
    desktop_protocols: true,
})?
defer bwl.Compositor.close(move c, mut poller)

c.add_world(mut poller, bwl.WorldConfig {
    id: bwl.DEFAULT_WORLD,
    kind: .Human,
    socket_name: "bwl-demo",
    seat_name: "seat0",
    focus_policy: .SingleActive,
    hidden_pacing: .HiddenHuman {},
    globals: bwl.GlobalScopePolicy.human(),
    initial_outputs: [bwl.OutputDescriptor { id: 1, name: "HEADLESS-1", width: 1280, height: 800 }],
})?

let events: Vec<bwl.CompositorEvent> = []
c.step(mut poller, .Some(16_000_000), now_ms, mut events)?
```

Minimal pure-Blood Wayland client opening a window on any host compositor (`niri`, `weston`, or `bwl`):

```blood
let poller = std.sys.Poll.open()?
let win = bwl.WaylandWindow.connect_env(
    bwl.ClientWindowConfig { title: "hello bwl", app_id: "bwl-demo", width: 640, height: 480 },
    mut poller,
    std.sys.Token { raw: 1 },
)?
defer bwl.WaylandWindow.close(move win, mut poller)
```

## Architecture

| Module | Responsibility |
|---|---|
| `wire.blood`, `transport.blood`, `object_map.blood` | Wayland binary wire framing (fixed-point, strings, arrays, `SCM_RIGHTS` fds), non-blocking Unix sockets, object ID tables |
| `codegen.blood`, `gen_main.blood`, `proto_xml.blood` | XML scanner and Blood protocol code generator (`bwl.gen_main`, enforcing `since` version guards) producing 43 `proto/*.blood` modules via `scripts/regen-proto.sh` |
| `compositor.blood`, `compositor_*.blood` | Multi-World Wayland compositor (`WorldConfig`, `GlobalScopePolicy`, `desktop_protocols`), client rehoming, per-World XKB keymaps & key repeat (`set_world_keymap`, `set_world_repeat_info`), security contexts, workspaces, foreign toplevels, output management |
| `seat.blood`, `surface.blood`, `shm.blood`, `dmabuf.blood` | `SingleActive` and `PerClientSpoofed` seats, dynamic Unicode XKB keymaps, `zwp_text_input_v3`, safe `pread` `wl_shm` + 8-wide SIMD blitting, `zwp_linux_dmabuf_v1` + `wp_linux_drm_syncobj_v1` explicit sync |
| `client.blood`, `client_types.blood` | Pure-Blood `WaylandWindow` client talking directly to host compositors over `wl_shm` |
| `scm.blood`, `c/scm_rights.c` | Minimal C23 FFI shim confined to `sendmsg`/`recvmsg` `SCM_RIGHTS`, `memfd_create`, and `pread` |

## Generated protocol bindings (43 modules in `proto/`)

- **Core, shell & windowing:** `wayland`, `xdg_shell`, `xdg_decoration_v1`, `xdg_activation_v1`, `xdg_dialog_v1`, `xdg_foreign_v2`, `xdg_output_v1`, `xdg_toplevel_drag_v1`, `xdg_toplevel_tag_v1`, `wlr_layer_shell_v1`, `ext_session_lock_v1`, `ext_workspace_v1`, `ext_foreign_toplevel_list_v1`, `wlr_foreign_toplevel_management_v1`
- **Surfaces, color & presentation:** `viewporter`, `fractional_scale_v1`, `single_pixel_buffer_v1`, `alpha_modifier_v1`, `ext_background_effect_v1`, `color_management_v1`, `presentation_time`, `tearing_control_v1`, `linux_dmabuf_v1`, `linux_drm_syncobj_v1`
- **Input, clipboard & seats:** `text_input_v3`, `cursor_shape_v1`, `relative_pointer_v1`, `pointer_constraints_v1`, `pointer_gestures_v1`, `keyboard_shortcuts_inhibit_v1`, `idle_inhibit_v1`, `ext_idle_notify_v1`, `primary_selection_v1`, `ext_data_control_v1`, `wlr_data_control_v1`, `virtual_keyboard_v1`, `wlr_virtual_pointer_v1`
- **Capture, outputs & isolation:** `wlr_screencopy_v1`, `ext_image_capture_source_v1`, `ext_image_copy_capture_v1`, `wlr_output_management_v1`, `wlr_output_power_management_v1`, `security_context_v1`

## What works

- **Multi-World compositor with scoped globals:** Run isolated Human and Agent Worlds inside one compositor (`WorldConfig` + `GlobalScopePolicy` + `desktop_protocols`), advertise desktop shell protocols selectively per World, isolate sandboxed clients via `wp_security_context_v1`, and rehome clients cleanly between Worlds.
- **Full keyboard, pointer & gesture input:** `PerClientSpoofed` (simultaneous active clients for headless agent sessions) and `SingleActive` focus policies; per-World custom XKB keymaps (`Compositor.set_world_keymap`) and repeat settings (`Compositor.set_world_repeat_info`); dynamic full-Unicode XKB keymaps up to `0x10ffff` (`xkb_keymap_with_unicode` / `Compositor.set_unicode_keymap`) without touching the clipboard; `zwp_text_input_v3`; pointer constraints, relative pointer, touchpad swipe/pinch/hold gestures, and `axis_source` + `axis_value120` wheel events.
- **Safe, fast buffers & explicit sync:** `pread`-based `wl_shm` reads (no `SIGBUS` on truncated unsealed client memfds), 8-wide SIMD blitting, window-local damage rectangles (`WindowDamaged.rects`), 60 Hz frame callbacks, `zwp_linux_dmabuf_v1` v4 (`DmabufBackend.Linear` built-in or external GPU backend), and `wp_linux_drm_syncobj_v1` timelines.
- **Verified live clients:** `wayland-info`, `foot`, `Alacritty`, `google-chrome-stable`, LibreOffice Calc, GTK4 (`gtk4-demo`), Qt6 (`kcalc`), `wlr-randr`, `lswt`, `wlrctl`, `wl-paste`, `wlopm`, and `es2gears_wayland` (Mesa EGL dmabuf @ ~62 FPS on AMD `renderD128`).

## Known limitations

- Built-in `DmabufBackend.Linear` supports `DRM_FORMAT_MOD_LINEAR` (`ARGB8888`, `XRGB8888`, `ABGR8888`, `XBGR8888`) via `mmap` + `DMA_BUF_IOCTL_SYNC` (zero GPU C library dependencies). Tiled/compressed GPU modifiers require plugging an external Vulkan/EGL readback layer into `DmabufBackend`.
- No server-side key repeat timer (compositor owners drive key repeat), no touch or tablet input yet.
- Linux `x86_64` only (`c/scm_rights.c` targets Linux 64-bit syscalls/ABI).

## Development & verification

With Blood `0.0.30` and `clang` on `PATH`, or via the Nix devShell (which provides Blood `0.0.30`, `clang`, `wayland-protocols`, `wlr-protocols`, `wayland-utils`, and `foot`):

```sh
nix develop --accept-flake-config -c blood pkg fetch
nix develop --accept-flake-config -c blood check
nix develop --accept-flake-config -c blood test
nix develop --accept-flake-config -c blood lint bwl
```

Run memory-scrubbed native tests:

```sh
BLOOD_NO_VERDICT_CACHE=1 BLOOD_RT_SCRUB=1 BLOOD_RT_NOCACHE=1 nix develop --accept-flake-config -c blood test
```

## Contributing

Pull requests are welcome — especially for touch/tablet protocols, GPU readback layers, and non-`x86_64` Linux/BSD ports. Run `blood check`, `blood test`, scrubbed native tests, and `blood lint` before opening a PR.

## License

MIT. See [LICENSE](LICENSE).
