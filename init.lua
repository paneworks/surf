-- surf configuration (Lua 5.4 via embedded luna)
local surf = require("surf")

-- Live palette sourcing and file watchers (lule / pywal / matugen).
-- surf.colors.source = "~/.cache/lule/colors.json"
-- surf.colors.auto_watch = true
-- surf.watch.json("~/.cache/lule/colors.json", { debounce_ms = 30, immediate = true }, function(data)
--   if data then surf.color.apply_wal(data) end
-- end)

-- Dynamic web page theming ("off", "none", "dynamic", "css", or "filter").
surf.web_theme = {
  enabled = false,
  mode = "dynamic",
  harmonize_accents = true,
  preserve_media = true,
  strength = 1.0,
  exclude = {},
}

-- Native content-filter ad and tracker blocker.
surf.adblock = {
  enabled = true,
  block = {},
  allow = {},
  lists = {},
}

-- Browser options.
surf.options.javascript = true
surf.options.load_images = true
surf.options.disk_cache = true
surf.options.strict_tls = true
surf.options.style = true
surf.options.dark_mode = "auto"
surf.options.scrollbars = true
surf.options.show_indicators = true
surf.options.smooth_scrolling = true
surf.options.site_quirks = true
surf.options.webgl = false
surf.options.geolocation = false
surf.options.inspector = false
surf.options.kiosk_mode = false
surf.options.ephemeral = false
surf.options.dns_prefetch = false
surf.options.media_manual_play = true
surf.options.pdfjs_viewer = true
surf.options.font_size = 14
surf.options.zoom_level = 1.0
surf.options.cookie_policies = "@Aa"
surf.options.default_charset = "UTF-8"
surf.options.surf_useragent = true
surf.options.strict_disable_js = false
-- Engine override (leave unset to use `surf engine default <name>`).
-- surf.options.engine = "wpe"
surf.options.width = 1280
surf.options.height = 800

-- Firefox MSD smooth scrolling and touchpad kinetic fling physics.
surf.scroll.enabled = true
surf.scroll.keyboard_smooth = true
surf.scroll.step_px = 100
surf.scroll.wheel_multiplier = 1.0
surf.scroll.touchpad_multiplier = 1.0
surf.scroll.spring_begin = 1250
surf.scroll.spring_regular = 1000
surf.scroll.spring_slowdown = 2000
surf.scroll.fling_enabled = true
surf.scroll.fling_friction = 0.002

-- Optional file and directory paths.
surf.paths.scriptfile = "~/.surf/script.js"
surf.paths.styledir = "~/.surf/styles"
surf.paths.certdir = "~/.surf/certificates"
surf.paths.cachedir = "~/.surf/cache"
surf.paths.cookiefile = "~/.surf/cookies.txt"

-- External helper commands.
surf.commands.prompt = "fuzzel --dmenu"
surf.commands.plumb = "xdg-open"
surf.commands.videoplay = "mpv --really-quiet"

-- Per-URI parameter overrides (first matching regex wins per option).
surf.uri_rules = {
  { match = "(://|\\.)suckless\\.org(/|$)", javascript = false, strict_tls = true },
}

-- Per-URI user stylesheets (resolved relative to surf.paths.styledir).
surf.styles = {
  { match = ".*", file = "default.css" },
}

-- Per-URI pinned TLS certificates (resolved relative to surf.paths.certdir).
surf.certs = {
  -- { match = "://intranet\\.local/", file = "intranet.pem" },
}

-- Pluggable sandbox defaults.
surf.sandbox.engine = "bwrap"
surf.sandbox.default_isolation = "full"
surf.sandbox.seccomp = "browser"
surf.sandbox.landlock = true
surf.sandbox.gpu = true
surf.sandbox.audio = false
surf.sandbox.dbus = "none"

-- Isolated container definitions and dynamic route hooks.
-- surf.container("work", {
--   badge = "WORK",
--   color = "#9ece6a",
--   isolation = "full",
--   strict = true,
--   fallback = "default",
--   match = { "github.com", "*.github.com", "re:^https://docs\\." },
--   options = { javascript = true, strict_tls = true },
--   sandbox = { gpu = true, audio = false, dbus = "portal" },
-- })

-- Keybindings: action string, { action = "...", arg = ... }, or false to unbind.
surf.keys["ctrl+="] = "zoom_in"
surf.keys["ctrl+-"] = "zoom_out"
surf.keys["ctrl+0"] = "zoom_reset"
surf.keys["ctrl+r"] = { action = "reload", arg = false }
surf.keys["ctrl+shift+r"] = { action = "reload", arg = true }
surf.keys["ctrl+j"] = { action = "scrollv", arg = 10 }
surf.keys["ctrl+k"] = { action = "scrollv", arg = -10 }
surf.keys["ctrl+shift+s"] = { action = "toggle", arg = "javascript" }
surf.keys["ctrl+shift+d"] = { action = "toggle", arg = "dark_mode" }
