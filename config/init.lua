-- surf configuration (Lua 5.4 via embedded luna)
local surf = require("surf")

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
surf.options.width = 1280
surf.options.height = 800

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

-- Keybindings: action string, { action = "...", arg = ... }, or false to unbind.
surf.keys["ctrl+g"] = "prompt_go"
surf.keys["ctrl+f"] = "prompt_find"
surf.keys["ctrl+r"] = { action = "reload", arg = false }
surf.keys["ctrl+shift+r"] = { action = "reload", arg = true }
surf.keys["ctrl+j"] = { action = "scrollv", arg = 10 }
surf.keys["ctrl+k"] = { action = "scrollv", arg = -10 }
surf.keys["ctrl+shift+s"] = { action = "toggle", arg = "javascript" }
surf.keys["ctrl+shift+d"] = { action = "toggle", arg = "dark_mode" }
