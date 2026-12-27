-- surf configuration (Lua 5.4 via embedded luna)
local surf = require("surf")

-- Color theme (string or { dark = "...", light = "..." }).
surf.theme = { dark = "tokyonight", light = "tokyonight-day" }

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

-- Overlay UI skin and chrome appearance ("tsugumori", "pixel", or "material").
surf.ui = {
  theme = "tsugumori",
  font = "monospace",
  font_size = 15,
  status_pill = true,
  progress_bar = true,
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
surf.options.zen_history = true
surf.options.search_engine = "duckduckgo"
surf.options.engine = "wpe"
surf.options.width = 1280
surf.options.height = 800

-- Search engines and bang shortcuts.
surf.engines = {
  duckduckgo = { bang = "!d", name = "DuckDuckGo", url = "https://duckduckgo.com/?q=%s" },
  github = { bang = "!gh", name = "GitHub", url = "https://github.com/search?q=%s" },
  wikipedia = { bang = "!w", name = "Wikipedia", url = "https://en.wikipedia.org/w/index.php?search=%s" },
}

-- Custom omnibar sources (shell command or live Lua callback).
-- Shell command source example (TSV lines: title<TAB>url<TAB>subtitle):
-- surf.sources.bookmarks = {
--   tag = "BM",
--   prefix = "b ",
--   priority = 80,
--   ttl_ms = 5000,
--   format = "tsv",
--   cmd = "cat ~/.surf/bookmarks.tsv",
-- }
--
-- Live Lua callback source example (using surf.read_file / surf.exec / surf.url_encode):
-- surf.source("notes", {
--   tag = "NOTE",
--   prefix = "n ",
--   priority = 90,
--   search = function(query)
--     local items = {}
--     local raw = surf.read_file("~/.surf/bookmarks.txt")
--     local q = string.lower(query or "")
--     for line in string.gmatch(raw, "[^\r\n]+") do
--       if q == "" or string.find(string.lower(line), q, 1, true) then
--         table.insert(items, {
--           title = line,
--           url = line,
--           subtitle = "bookmark",
--           tag = "NOTE",
--           score = 100,
--         })
--       end
--     end
--     if #items == 0 and q ~= "" then
--       local out = surf.exec("printf '%s' " .. "'" .. q .. "'")
--       table.insert(items, {
--         title = "Search notes: " .. out,
--         url = "https://duckduckgo.com/?q=" .. surf.url_encode(out),
--         subtitle = "live fallback",
--         tag = "NOTE",
--         score = 50,
--       })
--     end
--     return items
--   end,
-- })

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
--
-- surf.container("tor", {
--   badge = "TOR",
--   color = "#bb9af7",
--   isolation = "full",
--   ephemeral = true,
--   net = "isolated",
--   proxy = "socks5h://127.0.0.1:9050",
--   timezone = "UTC",
--   locale = "en_US.UTF-8",
--   sandbox = { gpu = false, audio = false, seccomp = "strict", allow_handoff = false },
-- })
--
-- surf.on.route(function(ev)
--   if ev.host == "ads.example.com" then
--     return { action = "block" }
--   end
--   if ev.host == "github.com" then
--     return { container = "work" }
--   end
-- end)

-- Keybindings: action string, { action = "...", arg = ... }, or false to unbind.
surf.keys["ctrl+l"] = "omnibar"
surf.keys["ctrl+f"] = "findbar"
surf.keys["ctrl+="] = "zoom_in"
surf.keys["ctrl+-"] = "zoom_out"
surf.keys["ctrl+0"] = "zoom_reset"
surf.keys["ctrl+shift+y"] = "cycle_ui_theme"
surf.keys["ctrl+r"] = { action = "reload", arg = false }
surf.keys["ctrl+shift+r"] = { action = "reload", arg = true }
surf.keys["ctrl+j"] = { action = "scrollv", arg = 10 }
surf.keys["ctrl+k"] = { action = "scrollv", arg = -10 }
surf.keys["ctrl+shift+s"] = { action = "toggle", arg = "javascript" }
surf.keys["ctrl+shift+d"] = { action = "toggle", arg = "dark_mode" }
