# surf

Wayland-first minimal browser written in [FOL](https://github.com/fol-lang/fol) 0.8.0. The core binary is ~2.9 MB with zero GTK, zero X11, and zero built-in chrome — just a pure edge-to-edge Wayland/EGL web viewport powered by dynamically loaded browser engine plugins (`wpe`, `cef`, and future `servo` / `ladybird`).

## Features

- **Tiny core + pluggable engines (`surf engine`):** Ship only the ~2.9 MB `surf` host and install engines on demand (`surf engine install wpe|cef`) into `~/.local/share/surf/engines/<name>/`, or build declarative Nix wrappers (`surf-wpe`, `surf-cef`, `surf-full`).
- **Dual engine backends:**
  - **WPEWebKit 2.54.6 (`wpe`):** Lightweight native Linux Wayland/DMA-BUF engine with 4-slot zero-copy `EGLImage` swapchain caching.
  - **Chromium CEF 158 (`cef`):** Full Chromium offscreen rendering with proprietary codecs (H.264/AAC) and Widevine CDM DRM enabled by default.
- **Firefox-grade smooth scrolling:** 240Hz RK4 critically-damped Mass-Spring-Damper (MSD) wheel/keyboard physics (ported from Mozilla Gecko's `AxisPhysicsMSDModel` / `ScrollAnimationMSDPhysics`), 1:1 touchpad tracking, APZ exponential kinetic fling, high-res Wayland `axis_value120`, and monitor refresh-rate sync (`wl_output.mode`).
- **Sandboxing & isolated containers:** Pluggable OS sandboxing (`bwrap` + `passt` + `seccomp-bpf` + Landlock) and per-site containers (`-p` / `--container`, `--ephemeral`) with independent storage, proxies, sandbox policies, and engine selection.
- **Modal Vim browsing:** Smooth `j`/`k`/`h`/`l`/`d`/`u`/`gg`/`G` scrolling, Shadow DOM-aware link hints (`f`/`F`), persistent quick marks (`m<key>` / `'<key>`), `gi` (focus input), `gu`/`gU` (ascend URL), `yt` (yank title), `P` (paste in new window), and `[[`/`]]` pagination.
- **Dynamic live web theming & adblock:** Oklch WCAG-aware page theming driven by `lule` / pywal / matugen ANSI palettes with live `inotify` reload and a dark-site CSS custom-property fast path, plus native content-filter ad/tracker blocking (`surf.adblock`).
- **Lua 5.4 configuration & IPC:** Embedded `luna` runtime with live reload on save, `org.suckless.surf` D-Bus service, and `SO_PEERCRED`-verified Unix RPC (`surf ctl`).

## Architecture

- `src/wayland/` — Pure-FOL Wayland client (`xdg-shell`, `zwp_linux_dmabuf_v1`, `wp_fractional_scale_v1`, `wp_viewporter`, `wp_cursor_shape_v1`, `wl_data_device`, `wl_seat` v8 with `axis_value120`/`axis_stop`, `wl_output.mode`, and `libxkbcommon`).
- `src/render/` — Pure-FOL GBM + EGL + GLES3.1 viewport compositor with a 4-slot LRU `EGLImage` DMABUF cache and SHM fallback.
- `src/core/` — Pure-FOL core: Firefox MSD + APZ scroll physics (`scroll.fol`), engine catalog/manifests (`engines.fol`), Thompson NFA regex, 32-parameter 3-tier config, containers, modal Vim state machine, Shadow DOM hints, quick marks, Oklch dynamic web theme, and native adblock rule builder.
- `src/cli/` — Clustered short/long flag parser (`parse.fol`), `surf engine` plugin manager (`engine.fol`), and `surf ctl` remote control (`ctl.fol`).
- `src/config/` — Embedded Lua 5.4 config engine (`luna`), `+validate-config`, and `inotify` live watchers.
- `src/ipc/` — Pure-FOL D-Bus 1.0 wire codec, portal color-scheme watcher, container host broker, and Unix socket RPC server.
- `src/sandbox/` & `native/sandbox_*.c` — Pluggable sandbox launcher (`bwrap` + `passt` + `seccomp` + Landlock).
- `src/platform/` & `native/` — ABI-versioned `EngineVtable` (`native/engine_vtable.h`), dynamic plugin loader (`native/libengine.so`), WPEWebKit plugin (`native/libengine_wpe.so`), and Chromium CEF plugin (`native/libengine_cef.so` + `native/surf-cef-helper`).

## Engine Plugin Manager (`surf engine`)

Multiple engines can be installed side-by-side in `$XDG_DATA_HOME/surf/engines/<name>/` (default `~/.local/share/surf/engines/<name>/`):

```sh
surf engine list                                    # show installed, bundled, available, and planned engines
surf engine install wpe                             # download & verify WPEWebKit bundle
surf engine install cef                             # download & verify CEF (H.264/AAC + Widevine) bundle
surf engine install cef --from ./surf-engine-cef-linux-x86_64.tar.zst
surf engine default cef                             # set persistent default engine (alias: surf engine use cef)
surf engine default                                 # print active default engine
surf engine path cef                                # print resolved libengine_cef.so path
surf engine update [name]                           # update installed engine(s)
surf engine remove wpe                              # uninstall a user engine
```

Engine resolution precedence: `--engine <name>` → container `engine` → `surf.options.engine` in `init.lua` → `$SURF_ENGINE` → saved `default` (`surf engine default`) → `wpe`.

## Nix Flake & Development

The flake splits the tiny core binary from engine bundles and declarative NixOS wrappers:

```sh
nix build .#surf               # ~2.9 MB core binary (zero WPE/CEF/Widevine in closure)
nix build .#surf-wpe           # declarative core + WPEWebKit
nix build .#surf-cef           # declarative core + CEF (proprietary H.264/AAC + Widevine ON)
nix build .#surf-full          # declarative core + both WPE and CEF
nix build .#engine-bundle-wpe  # portable surf-engine-wpe-linux-x86_64.tar.zst + .sha256
nix build .#engine-bundle-cef  # portable surf-engine-cef-linux-x86_64.tar.zst + .sha256
nix build .#engines-manifest   # engines.json manifest with SHA-256 digests
```

To build CEF with open-source codecs only: `surf-cef.override { proprietaryCodecs = false; }`.

Local dev recipes are defined in `.make.lua` for [oslo](https://github.com/termworks/oslo):

```sh
nix develop              # enter dev shell
oslo make                # list all recipes
oslo make bridge         # compile native engine and sandbox shared libraries
oslo make build          # build release binary (.fol/install/bin/surf)
oslo make test           # run headless test suite
oslo make verify         # fmt-check + check + test
oslo make configs        # install init.lua to $XDG_CONFIG_HOME/surf/
```

## CLI Usage

```sh
surf [options] [uri]
```

| Flag | Description |
| --- | --- |
| `--engine <name>` | Select engine plugin (`wpe`, `cef`, ...) |
| `-p`, `--container <name>` | Launch or route into isolated container `<name>` |
| `--ephemeral` | Launch an isolated RAM-only ephemeral container |
| `--sandbox <engine>` / `--no-sandbox` | Override sandbox engine (`bwrap`, `landlock`, `none`) |
| `-s`/`-S`, `-i`/`-I`, `-d`/`-D`, `-t`/`-T` | Disable/enable JS, images, disk cache, strict TLS |
| `-m`/`-M`, `-n`/`-N`, `-f`/`-F`, `-k`/`-K` | Disable/enable styles, inspector, fullscreen, kiosk |
| `-a <policies>`, `-c <file>`, `-C <css>`, `-r <js>` | Cookie policies, cookie file, stylesheet, user script |
| `-u <ua>`, `-z <zoom>`, `-w` | User-Agent, initial zoom level, print instance ID |
| `--instance-id <id>`, `--config <path\|NONE>` | Explicit IPC instance ID, custom Lua config |
| `--clean`, `--noplugin`, `+validate-config [path]` | Ignore config / skip plugins / validate Lua config |

### Remote Control (`surf ctl`)

```sh
surf ctl list                          # list running surf instances
surf ctl containers                    # list active containers
surf ctl uri <id>                      # print current URI
surf ctl go <id> <url>                 # navigate instance
surf ctl find <id> <text>              # search page text
surf ctl open [-p <name>] <url>        # open URL in container or active instance
```

## Keybindings & Vim Mode

Default bindings (customizable or unbindable via `surf.keys` in `init.lua`):

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+g` / `Ctrl+Shift+f` | External Wayland URL / find prompt (`surf.commands.prompt`) |
| `Ctrl+n`, `F3` / `Ctrl+Shift+n`, `Shift+F3` | Next / previous find match |
| `Ctrl+=`, `Ctrl++` / `Ctrl+-` / `Ctrl+0` | Zoom in (+10%) / out (-10%) / reset (100%) |
| `Ctrl+r`, `F5` / `Ctrl+Shift+r`, `Ctrl+F5` | Reload / hard reload |
| `Alt+Left`, `Ctrl+h`, `Ctrl+[` / `Alt+Right`, `Ctrl+Shift+l`, `Ctrl+]` | History back / forward |
| `Escape` | Stop loading (or return to Vim NORMAL mode) |
| `Ctrl+j`/`Ctrl+k`, `Ctrl+d`/`Ctrl+b`, `Ctrl+Home`/`Ctrl+End` | Smooth scroll down/up, half-page, top/bottom |
| `Ctrl+i` / `Ctrl+u` | Smooth scroll right / left |
| `Ctrl+t` / `Ctrl+Shift+e` / `Ctrl+w`, `Ctrl+q` | New window (same container) / duplicate / close |
| `Ctrl+y` / `Ctrl+p` / `Ctrl+Alt+t` | Copy URL / paste & go / TLS certificate view |
| `F11` / `F12` | Fullscreen / inspector |
| `Ctrl+Shift+{a,c,s,i,b,t,m,d,w}` | Toggle cookies, caret, JS, images, scrollbars, TLS, styles, dark mode, web theme |

**Vim NORMAL mode:** `j`/`k`/`h`/`l`, `d`/`u`, `gg`/`G` (smooth scroll), `f`/`F` (link hints, same/new window), `m<k>`/`'<k>` (quick marks), `gi` (focus input), `gu`/`gU` (ascend URL / origin), `yy`/`yt` (yank URL / title), `p`/`P` (paste & go, same/new window), `[[`/`]]` (prev/next page), `H`/`L` (back/forward), `r`/`R` (reload), `i` (INSERT mode).

## Lua 5.4 Configuration

Loaded from `$XDG_CONFIG_HOME/surf/init.lua` and hot-reloaded on save. See [init.lua](init.lua) for a complete template:

```lua
local surf = require("surf")

surf.options.javascript = true
surf.options.dark_mode = "auto"
surf.options.width = 1280
surf.options.height = 800

-- Firefox MSD smooth scrolling & touchpad kinetic fling
surf.scroll.enabled = true
surf.scroll.step_px = 100
surf.scroll.spring_begin = 1250
surf.scroll.spring_regular = 1000
surf.scroll.spring_slowdown = 2000
surf.scroll.fling_friction = 0.002

-- Native content-filter ad/tracker blocker
surf.adblock.enabled = true
surf.adblock.allow = { "example.org" }

-- Live dynamic web theme driven by lule/pywal/matugen colors.json
surf.colors.source = "~/.cache/lule/colors.json"
surf.web_theme.enabled = true
surf.web_theme.mode = "dynamic"

-- Isolated containers (can mix engines per container)
surf.container("media", {
  engine = "cef",
  isolation = "full",
  match = { "netflix.com", "*.netflix.com", "open.spotify.com" },
  sandbox = { gpu = true, audio = true, dbus = "none" },
})

surf.keys["ctrl+shift+r"] = { action = "reload", arg = true }
```

Validate before launching:

```sh
surf +validate-config ~/.config/surf/init.lua
```

## Testing

The headless test suite in `test/` tests `core`, `cli`, `config`, `ipc`, and `sandbox` without requiring a Wayland compositor or browser engine:

```sh
oslo make test   # or: fol code test
```

## License

MIT. See [LICENSE](LICENSE).
