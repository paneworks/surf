# Changelog

## [0.1.1] - 2026-12-30

### <!-- 1 -->🐛 Bug Fixes

- Remap bright hover and focus surfaces

### <!-- 4 -->⚡ Performance

- Eliminate white flash on navigation

## [0.1.0] - 2026-12-30

### <!-- 0 -->⛰️  Features

- Add surf engine default command
- Add surf engine plugin manager
- Add Firefox MSD smooth scroll
- Add pluggable CEF 151 Widevine backend
- Add link hints, marks, power motions
- Color top progress bar with accent
- Wire document-start web theme and tests
- Add hybrid DOM and media web themer
- Add Oklch surfaces and semantic hues
- Add scripts, bg color, soup fetch
- Wire live inotify palette and web theme
- Add Lua colors, web_theme, watches
- Add ANSI palette and web theme engine
- Spawn independent container windows
- Wire jailed containers and modal vim
- Add broker socket, CLI flags, UI badges
- Add Lua sandbox and container API
- Add container model and modal vim
- Add WPE proxy, ITP, data/cache dirs
- Add pluggable C/FOL sandbox ABI
- Omnibar select-all and UI RPC cmds
- Switch browser to Wayland and WPE
- Wire pluggable engine FFI layer
- Add EGL compositor and overlay UI
- Add pure-FOL Wayland and xkb shell
- Add pluggable ABI and WPE plugin
- Handle scroll edge, window, zoom pill
- Add extensive default keybindings
- Wire omnibar, progress, and reload
- Add omnibar ui and source merging
- Store theme, engines, and sources
- Add lua sources and theme api
- Bind ctrl+l omnibar and skin cycle
- Add zen history and bangs
- Add 15 palettes and 3 ui skins
- Bind overlay ui and css apis
- Implement gtk3 omnibar overlay
- Add overlay ui bridge contract
- Wire main entrypoint and routing
- Add unified wayland main event loop
- Add webkit policy and tls handlers
- Add browser actions and key dispatch
- Add browser client state management
- Add lua and cli config application
- Add app module exports and version
- Add peercred unix rpc server
- Add lua config loader and watch
- Add embedded lua 5.4 host
- Add surf ctl dbus remote control
- Add surf flag and subcommand parser
- Add surf dbus server and portal
- Add pure-fol dbus 1.0 wire codec
- Add wayland async menu launcher
- Add key and mouse binding tables
- Add tls diagnostic html generator
- Add title and indicator formatter
- Add uri normalization and plumbing
- Add surf-wayland default config
- Add 32 browser params and merge
- Add tilde and secure path helpers
- Add pikevm matcher implementation
- Add thompson nfa regex parser
- Add ergonomic bridge wrapper
- Add dynamic library discovery
- Bind webkit bridge via add_c_import
- Implement gtk3 webkit2gtk bridge
- Add dynamic bridge loader shim
- Define bridge vtable interface
- Add iso c99 webkit bridge header

### <!-- 1 -->🐛 Bug Fixes

- Avoid post-fork stack canary abort
- Preserve iframe transparency and scheme
- Add incremental subtree and CSS hooks
- Refine SVG masks, shadow DOM, dividers
- Font TTC weights, blur, overlay UI
- Vsync release, linear dmabuf, scale

### <!-- 2 -->🚜 Refactor

- Use libargs and libhash
- Use libcode and FOL 0.8 VM
- Use libdata for JSON and TSV
- Use libregx and libcolr
- Remove built-in overlay UI and menus
- Drop surf_ prefix on files
- Split files and flatten root config
- Flatten folders and split files
- Flatten bridge and dynlib
- Merge dbus and split under 500 LOC
- Split lua host under 500 LOC
- Split C bridge files <=500 LOC

### <!-- 3 -->📚 Documentation

- Update README for current architecture
- Document fol surf architecture and usage

### <!-- 4 -->⚡ Performance

- Add adblock, EGLImage cache, dark fast path
- Eliminate web-theme scroll recalcs
- Pace frames on vblank and smooth scroll
- Use glFlush and GPU progress bar
- Enable tiled dmabuf and 2d canvas

### <!-- 6 -->🧪 Testing

- Add palette, web theme, and Lua watch tests
- Add sandbox, container, and modal vim tests
- Cover expanded keybindings and docs
- Add theme, sources, and lua query tests
- Add dbus, lua config, and ipc tests
- Add paths, uri, title, and tls tests
- Add headless cli and params test suites

### <!-- 7 -->⚙️ Miscellaneous Tasks

- V0.1.0
- Add cast config and lock flake for release
- Document theme and lua sources
- Add default init.lua example
- Add oslo make recipes and bridge rules
- Initialize repository scaffold

### Build

- Wire 7 fol-libs deps into build and flake
- Add proprietaryCodecs CEF option
- Bundle libsandbox, bwrap, and passt
- Switch flake, make, tests, docs to WPE
- Add WPEWebKit 2.54.6 derivation
- Add sqlite3 to surf runtime path
- Define fol build graph and lockfile
- Configure nix flake and dev shell

<!-- WARP -->
