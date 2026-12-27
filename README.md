# surf

Wayland-first minimal browser written in [FOL](https://github.com/fol-lang/fol) 0.8.0 with a pure-FOL Wayland/EGL/FreeType2 shell and a pluggable C engine ABI backed by WPEWebKit 2.54.6 (`WPEPlatform 2.0`). Zero GTK3, zero GCR-3, and zero X11 dependencies.

## Architecture

The Wayland shell, EGL/GLES3 compositor, FreeType2 glyph renderer, overlay UI (omnibar, findbar, progress bar, status pill), CLI parsing, configuration, IPC, and D-Bus wire codecs are implemented in pure FOL. Web rendering is isolated behind a narrow pluggable C ABI (`native/engine.h`) loaded dynamically via `native/libengine.so`, which resolves `libengine_<name>.so` plugins (defaulting to `wpe` -> `native/libengine_wpe.so`):

- `src/wayland/` — Pure-FOL Wayland wire client, `xdg-shell`, `zwp_linux_dmabuf_v1`, `wl_data_device` clipboard, `wl_seat` pointer/keyboard/scroll, and `libxkbcommon` keymap + Compose handling.
- `src/render/` — Pure-FOL GBM + EGL + GLES3.1 renderer importing zero-copy DMABUF (and SHM fallback) web frames, FreeType2 font rasterization (`fc-match` discovery), and themed overlay UI widgets.
- `src/core/` — Flat core library: Thompson NFA regex engine, path/permission helpers, 32-parameter config & 3-tier priority rules, URI normalization & plumb gating, 9-character status indicator & title formatting, TLS error & certificate inspection HTML rendering, key/button bindings, external prompts, UI themes, and omnibar sources.
- `src/cli/` — Clustered short-flag and long-flag parser (`parse.fol`, including `--engine <name>`) plus `surf ctl` D-Bus remote control (`ctl.fol`).
- `src/config/` — Embedded Lua 5.4 config loader (`luna`), validation (`+validate-config`), and `inotify` live reload watcher.
- `src/ipc/` — Pure-FOL D-Bus 1.0 binary wire codec, SASL EXTERNAL auth, `org.suckless.surf` server/client, desktop portal color-scheme tracking, and fail-closed `SO_PEERCRED` Unix domain socket RPC server (`$XDG_RUNTIME_DIR/surf/<pid>.sock`).
- `src/platform/` & `native/` — Flat dynamic FFI wrapper (`src/platform/`) over `native/libengine.so` and the WPEWebKit 2.54.6 (`WPEPlatform 2.0`) plugin `native/libengine_wpe.so`, driving offscreen DMABUF/SHM web views and a unified GLib + POSIX `poll` loop.

## Pluggable Engines

Select a rendering engine plugin at launch with `--engine <name>` (default `wpe`). `libengine.so` resolves `libengine_<name>.so` from `$SURF_ENGINE_DIR`, executable-relative `../lib/surf`, `native/`, and system library paths:

```sh
surf --engine wpe https://example.org
SURF_ENGINE_DIR=/path/to/plugins surf --engine custom https://example.org
```

## Development & Build

The Nix flake builds `wpewebkit` 2.54.6 (`nix/wpewebkit.nix`) and provides the FOL 0.8.0 toolchain, `libxkbcommon`, `libgbm`, `libdrm`, `libGL`, `mesa`, `freetype`, `fontconfig`, `libepoxy`, `glib-networking`, GStreamer plugins, and `nixGL`. Build tasks are defined in `.make.lua` for [oslo](https://github.com/termworks/oslo):

```sh
nix develop              # enter dev shell (or auto-loaded via .env.lua)
oslo make                # list all recipes
oslo make bridge         # compile native/libengine_wpe.so and native/libengine.so
oslo make build          # build release binary (.fol/install/bin/surf)
oslo make run --args='--help'
oslo make check          # typecheck and verify proofs
oslo make test           # run headless test suite
oslo make verify         # fmt-check + check + test
oslo make configs        # install init.lua to $XDG_CONFIG_HOME/surf/
oslo make install        # install binary and libengine*.so to $PREFIX
```

## CLI Usage

```sh
surf [options] [uri]
```

Common options:

| Flag | Description |
| --- | --- |
| `-s` / `-S` | Disable / enable JavaScript |
| `-i` / `-I` | Disable / enable image loading |
| `-d` / `-D` | Disable / enable disk cache |
| `-t` / `-T` | Disable / enable strict TLS |
| `-m` / `-M` | Disable / enable user stylesheets |
| `-n` / `-N` | Disable / enable web inspector |
| `-f` / `-F` | Start windowed / fullscreen |
| `-k` / `-K` | Disable / enable kiosk mode |
| `-a <policies>` | Cookie policy cycle order (default `@Aa`) |
| `-c <cookiefile>` | Cookie storage path |
| `-C <stylefile>` | Force user stylesheet (overrides site styles) |
| `-r <scriptfile>` | User JavaScript file |
| `-u <useragent>` | Override User-Agent string |
| `-z <zoom>` | Initial zoom level (float) |
| `-w` | Print instance ID when window is ready |
| `--engine <name>` | Select rendering engine plugin (`libengine_<name>.so`, default `wpe`) |
| `--instance-id <id>` | Set explicit D-Bus/RPC instance ID |
| `--config <path\|NONE>` | Load specific Lua config (or disable with `NONE`) |
| `--clean` / `--noplugin` | Ignore user config / skip plugin loading |
| `+validate-config [path]` | Validate Lua config file and exit |

Short flags can be clustered (`surf -sdi -z1.25 https://suckless.org`), and `--` terminates option parsing before dash-prefixed URIs.

### Remote Control (`surf ctl`)

```sh
surf ctl list                  # list running surf instance IDs
surf ctl uri <id>              # print current URI of instance
surf ctl go <id> <url>         # navigate instance to URL
surf ctl find <id> <text>      # search page text
surf ctl open <url>            # navigate active instance or launch surf
```

## Keybindings & Overlay UI

Default keybindings combine standard browser ergonomics with classic `surf` shortcuts (all customizable or unbindable via `surf.keys` in `init.lua`):

| Shortcut | Action |
| --- | --- |
| `Ctrl+l`, `Ctrl+g`, `Alt+d`, `F6` | Open floating omnibar (URL, history, Zen/Firefox places, `?bang` search, Lua sources) |
| `Ctrl+Shift+g` | External Wayland dmenu prompt (`surf.commands.prompt`) |
| `Ctrl+f`, `Ctrl+/` | Open overlay findbar (`Ctrl+n`/`F3` next, `Ctrl+Shift+n`/`Shift+F3` prev) |
| `Ctrl+=`, `Ctrl++`, `Ctrl+KP_Add`, `Ctrl+Shift+k` | Zoom in (+10%) |
| `Ctrl+-`, `Ctrl+KP_Subtract`, `Ctrl+Shift+j` | Zoom out (-10%) |
| `Ctrl+0`, `Ctrl+KP_0`, `Ctrl+Shift+q` | Reset zoom to 100% |
| `Ctrl+r`, `F5` / `Ctrl+Shift+r`, `Ctrl+F5` | Reload / hard reload (bypass cache) |
| `Alt+Left`, `Ctrl+h`, `Ctrl+[` / `Alt+Right`, `Ctrl+Shift+l`, `Ctrl+]` | Navigate back / forward |
| `Escape` | Stop loading |
| `Ctrl+j` / `Ctrl+k`, `Ctrl+d` / `Ctrl+b`, `Ctrl+Home` / `Ctrl+End` | Scroll down/up, half-page, top/bottom |
| `Ctrl+i` / `Ctrl+u` | Scroll right / left |
| `Ctrl+t` / `Ctrl+Shift+e` / `Ctrl+w`, `Ctrl+q` | New window / duplicate page / close window |
| `Ctrl+y` / `Ctrl+p` / `Ctrl+Alt+t` | Copy URL / paste & go / inspect TLS certificate HTML |
| `F11` / `F12`, `Ctrl+Shift+o` / `Ctrl+Shift+y` | Fullscreen / inspector / cycle UI skin (`tsugumori`, `pixel`, `material`) |
| `Ctrl+Shift+{a,c,s,i,b,t,m,d}` | Toggle cookies, caret, JS, images, scrollbars, strict TLS, styles, dark mode |

## D-Bus Interface

Each running process registers on the session bus under `org.suckless.surf.instance<pid>` (and claims `org.suckless.surf` if available) at object path `/org/suckless/surf`, interface `org.suckless.surf`:

- `GetURI(s instance_id) -> (s uri)`
- `Go(s instance_id, s uri)`
- `Find(s instance_id, s text)`
- `ListInstances() -> (as instances)`
- Signal `URIChanged(s instance_id, s uri)`

Standard `org.freedesktop.DBus.Introspectable.Introspect` and `org.freedesktop.DBus.Peer.Ping` are also served. For local scripting without D-Bus, a `SO_PEERCRED`-verified Unix socket accepts newline-delimited commands (`ping`, `list`, `uri`, `go`, `find`, `eval`) at `$XDG_RUNTIME_DIR/surf/<pid>.sock`.

## Lua 5.4 Configuration

Configuration is loaded from `$XDG_CONFIG_HOME/surf/init.lua` (default `~/.config/surf/init.lua`) using the embedded `luna` Lua 5.4 runtime and hot-reloaded on save via `inotify`. See [init.lua](init.lua) for a full starter template:

```lua
local surf = require("surf")

surf.options.javascript = true
surf.options.dark_mode = "auto" -- true, false, "dark", "light", or "auto"
surf.options.font_size = 14
surf.options.zoom_level = 1.0
surf.options.width = 1280
surf.options.height = 800

surf.paths.cookiefile = "~/.surf/cookies.txt"
surf.commands.prompt = "fuzzel --dmenu"
surf.commands.plumb = "xdg-open"
surf.commands.videoplay = "mpv --really-quiet"

surf.uri_rules = {
  { match = "(://|\\.)suckless\\.org(/|$)", javascript = false, strict_tls = true },
}

surf.styles = {
  { match = ".*", file = "default.css" },
}

surf.keys["ctrl+g"] = "prompt_go"
surf.keys["ctrl+shift+r"] = { action = "reload", arg = true }
surf.keys["ctrl+p"] = false -- unbind
```

Validate changes before launching:

```sh
surf +validate-config ~/.config/surf/init.lua
```

Parameter precedence follows three tiers: defaults (`0`) < per-URI rules (`1`) < CLI flags (`2`).

## Testing

The test suite in `test/` imports only pure-FOL modules (`src/core`, `src/cli`, `src/config`, `src/ipc`) and runs headlessly without WPEWebKit, EGL, or a Wayland compositor:

```sh
oslo make test   # or: fol code test
```

## License

MIT. See [LICENSE](LICENSE).
