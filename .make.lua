-- surf build recipes for oslo make.

local make = oslo.make

local NAME = "surf"
local VERSION = (function()
  local tag = oslo.run{ "git", "describe", "--tags", "--abbrev=0", capture = true }
  if tag.ok then
    local v = (tag.out or ""):match("^%s*v?([^%s]+)")
    if v then return v end
  end
  local f = io.open("build.fol", "r")
  if f then
    local text = f:read("*a")
    f:close()
    local v = text:match('version%s*=%s*"([^"]+)"')
    if v then return v end
  end
  return "0.1.0"
end)()
local PREFIX = os.getenv("PREFIX") or (os.getenv("HOME") .. "/.local")
local PROFILE = os.getenv("PROFILE") or "release"
local FOL_BIN = os.getenv("FOL_BIN") or "fol"

local BRIDGE_IMPL_SRCS = {
  "native/surf_webkit_rt.c",
  "native/surf_webkit_signals.c",
  "native/surf_webkit_client.c",
  "native/surf_webkit_view.c",
  "native/surf_webkit_settings.c",
  "native/surf_webkit_ui.c",
  "native/surf_webkit_omnibar.c",
}
local BRIDGE_IMPL_HDRS = {
  "native/surf_webkit.h",
  "native/surf_webkit_impl.h",
  "native/surf_webkit_internal.h",
}
local BRIDGE_IMPL_SO  = "native/libsurf_webkit_impl.so"
local BRIDGE_LOAD_SRCS = {
  "native/surf_webkit_loader.c",
  "native/surf_webkit_loader_ui.c",
}
local BRIDGE_LOAD_HDRS = {
  "native/surf_webkit.h",
  "native/surf_webkit_impl.h",
  "native/surf_webkit_loader.h",
}
local BRIDGE_SO       = "native/libsurf_webkit.so"

local function run_fol(args, opts)
  local cmd = { FOL_BIN }
  for _, v in ipairs(args) do cmd[#cmd + 1] = v end
  if opts and opts.capture then
    cmd.capture = true
    return oslo.run(cmd)
  end
  assert(oslo.run(cmd).ok, "fol command failed")
end

------------------------------------------------------------------ reporting

local function dim(text)
  return oslo.ui.style(text, { dim = true })
end

local function line(label, value)
  print(dim(oslo.ui.pad(label, 8)) .. value)
end

local function grouped(n)
  local text = tostring(math.floor(n))
  local out = text:sub(-3)
  local at = #text - 3
  while at > 0 do
    out = text:sub(math.max(1, at - 2), at) .. "," .. out
    at = at - 3
  end
  return out
end

local function linkage(path)
  local segments = oslo.run{ "readelf", "-l", path, capture = true }
  if not segments.ok then return nil end
  local dynamic = oslo.run{ "readelf", "-d", path, capture = true }
  if (segments.out or ""):find("program interpreter") or (dynamic.out or ""):find("NEEDED") then
    return "dynamic"
  end
  return "static"
end

local function report(path)
  local stat = oslo.fs.stat(path)
  if not stat then return end
  local megabytes = ("%.2f MB"):format(stat.size / 1048576)

  print("")
  print(oslo.ui.title(("%s %s   %s"):format(NAME, VERSION, megabytes)))
  line("binary", path)
  line("size", megabytes .. dim("   " .. grouped(stat.size) .. " bytes"))

  local kind = linkage(path)
  if kind == "static" then
    line("linking", oslo.ui.style("✓ static", { fg = "green" }) ..
                    dim("   no runtime dependencies"))
  elseif kind == "dynamic" then
    line("linking", oslo.ui.style("dynamic", { fg = "yellow" }) ..
                    dim("   needs a matching libc on the target machine"))
  end
  print("")
end

local function need(tool, why)
  assert(oslo.run{ "sh", "-c", "command -v " .. tool, capture = true }.ok, why)
end

local function fol_sources()
  local found = oslo.run{ "find", "build.fol", "binds.fol", "src", "test", "-type", "f", "-name", "*.fol", capture = true }
  local files = {}
  for path in (found.out or ""):gmatch("[^\n]+") do
    files[#files + 1] = path
  end
  table.sort(files)
  return files
end

------------------------------------------------------------------ metadata

make.recipe{
  name = "version",
  desc = "what this checkout calls itself",
  run = function() print(("%s v%s"):format(NAME, VERSION)) end,
}

make.recipe{
  name = "release",
  desc = "cut a version: --type patch | minor | major | M.m.p",
  params = { { "--type", desc = "patch | minor | major | M.m.p" } },
  run = function(a)
    need("git-rel", "git-rel is not installed; install it first")
    assert(type(a.type) == "string",
           "which release? make release --type patch|minor|major|M.m.p")
    sh.git("rel", a.type)
  end,
}

make.recipe{
  name = "changelog",
  desc = "regenerate CHANGELOG.md",
  run = function()
    need("git-cliff", "git-cliff is not installed; install it first")
    sh.git("cliff", "-o", "CHANGELOG.md")
  end,
}

------------------------------------------------------------------ configuration

local function project_root()
  local top = oslo.run{ "git", "rev-parse", "--show-toplevel", capture = true }
  local path = top.ok and (top.out or ""):match("^%s*(.-)%s*$") or ""
  if path ~= "" then return path end
  return oslo.sys.pwd()
end

make.recipe{
  name = "configs",
  desc = "install init.lua into $XDG_CONFIG_HOME/surf/init.lua",
  params = { { "--dest", desc = "somewhere other than the config directory" } },
  run = function(a)
    local top = project_root()
    local source = top .. "/init.lua"
    if not oslo.fs.stat(source) then
      print("no init.lua in " .. top .. "; nothing to install")
      return
    end

    local dest = a.dest
    if not dest then
      local config = os.getenv("XDG_CONFIG_HOME")
      if not config or config == "" then config = os.getenv("HOME") .. "/.config" end
      dest = config .. "/" .. NAME
    end
    sh.mkdir("-p", dest)
    sh.install("-m", "0644", source, dest .. "/init.lua")
    print("init.lua -> " .. dest .. "/init.lua")
  end,
}

------------------------------------------------------------------ native bridge

local function split_words(text)
  local out = {}
  for w in (text or ""):gmatch("%S+") do out[#out + 1] = w end
  return out
end

local function file_is_fresh(target, deps)
  local parts = { "[ -f '" .. target .. "' ]" }
  for _, dep in ipairs(deps) do
    parts[#parts + 1] = "[ '" .. target .. "' -nt '" .. dep .. "' ]"
  end
  local res = oslo.run{ "sh", "-c", table.concat(parts, " && "), capture = true }
  return res.ok
end

local function concat_lists(a, b)
  local out = {}
  for _, v in ipairs(a) do out[#out + 1] = v end
  for _, v in ipairs(b) do out[#out + 1] = v end
  return out
end

make.recipe{
  name = "bridge",
  desc = "compile native/libsurf_webkit_impl.so and native/libsurf_webkit.so",
  run = function()
    local need_impl = not file_is_fresh(BRIDGE_IMPL_SO, concat_lists(BRIDGE_IMPL_SRCS, BRIDGE_IMPL_HDRS))
    local need_load = not file_is_fresh(BRIDGE_SO, concat_lists(BRIDGE_LOAD_SRCS, BRIDGE_LOAD_HDRS))
    if not need_impl and not need_load then return end

    need("cc", "C compiler (cc) is required to build the webkit bridge")

    if need_impl then
      need("pkg-config", "pkg-config is required to query GTK3/WebKit2GTK/GCR flags")
      local cflags = oslo.run{ "pkg-config", "--cflags", "gtk+-3.0", "webkit2gtk-4.1", "gcr-3", capture = true }
      assert(cflags.ok, "pkg-config --cflags failed for gtk+-3.0 webkit2gtk-4.1 gcr-3")
      local libs = oslo.run{ "pkg-config", "--libs", "gtk+-3.0", "webkit2gtk-4.1", "gcr-3", capture = true }
      assert(libs.ok, "pkg-config --libs failed for gtk+-3.0 webkit2gtk-4.1 gcr-3")

      local cmd = {
        "cc", "-shared", "-fPIC", "-O2",
        "-Wall", "-Wextra", "-Wno-deprecated-declarations",
        "-DGCR_API_SUBJECT_TO_CHANGE",
        "-Wl,-soname,libsurf_webkit_impl.so",
      }
      for _, flag in ipairs(split_words(cflags.out)) do cmd[#cmd + 1] = flag end
      for _, src in ipairs(BRIDGE_IMPL_SRCS) do cmd[#cmd + 1] = src end
      cmd[#cmd + 1] = "-o"
      cmd[#cmd + 1] = BRIDGE_IMPL_SO
      for _, flag in ipairs(split_words(libs.out)) do cmd[#cmd + 1] = flag end
      assert(oslo.run(cmd).ok, "failed to compile " .. BRIDGE_IMPL_SO)
    end

    if need_load then
      local cmd = {
        "cc", "-shared", "-fPIC", "-O2",
        "-Wall", "-Wextra",
        "-Wl,-soname,libsurf_webkit.so",
      }
      for _, src in ipairs(BRIDGE_LOAD_SRCS) do cmd[#cmd + 1] = src end
      cmd[#cmd + 1] = "-o"
      cmd[#cmd + 1] = BRIDGE_SO
      cmd[#cmd + 1] = "-Wl,--as-needed"
      cmd[#cmd + 1] = "-ldl"
      assert(oslo.run(cmd).ok, "failed to compile " .. BRIDGE_SO)
    end
  end,
}

---------------------------------------------------------------------------- fol

local function runtime_rpath()
  local dirs = {
    "$ORIGIN/../lib/surf",
    "$ORIGIN/../../../native",
    "/run/opengl-driver/lib",
    "/run/current-system/sw/lib",
  }
  local seen = {}
  for _, d in ipairs(dirs) do seen[d] = true end
  local pkgs = {
    "gtk+-3.0", "webkit2gtk-4.1", "gcr-3", "glib-2.0", "wayland-client",
  }
  for _, pkg in ipairs(pkgs) do
    local res = oslo.run{ "pkg-config", "--variable=libdir", pkg, capture = true }
    if res.ok then
      local dir = (res.out or ""):match("^%s*(.-)%s*$")
      if dir ~= "" and not seen[dir] and not oslo.fs.stat(dir .. "/libc.so.6") then
        seen[dir] = true
        dirs[#dirs + 1] = dir
      end
    end
  end
  return table.concat(dirs, ":")
end

local function make_portable(path)
  local has_pe = oslo.run{ "sh", "-c", "command -v patchelf", capture = true }
  if not has_pe.ok then return end
  local interp = "/lib64/ld-linux-x86-64.so.2"
  local rp = runtime_rpath()
  local nix_cc = os.getenv("NIX_CC")
  if nix_cc and nix_cc ~= "" then
    local f = io.open(nix_cc .. "/nix-support/dynamic-linker", "r")
    if f then
      local dl = (f:read("*a") or ""):match("^%s*(.-)%s*$")
      f:close()
      if dl ~= "" then
        interp = dl
        local dl_dir = dl:match("^(.*)/[^/]+$")
        if dl_dir and dl_dir ~= "" then rp = rp .. ":" .. dl_dir end
      end
    end
  end
  oslo.run{ "patchelf", "--set-interpreter", interp, "--set-rpath", rp, path }
end

make.recipe{
  name = "build",
  desc = "the binary",
  deps = { "bridge" },
  run = function()
    run_fol({ "code", "--profile", PROFILE, "build" })
    make_portable(".fol/install/bin/" .. NAME)
    report(".fol/install/bin/" .. NAME)
  end,
}
make.alias("b", "build")

make.recipe{
  name = "run",
  desc = "run it: bare words pass through, flags go in --args",
  deps = { "bridge" },
  params = { { "--args", desc = "a quoted argument string, for arguments starting with a dash" } },
  run = function(a)
    local argv = { "code", "--profile", PROFILE, "run", "--" }
    for _, word in ipairs(a.rest or {}) do argv[#argv + 1] = word end
    if type(a.args) == "string" then
      for word in a.args:gmatch("%S+") do argv[#argv + 1] = word end
    end
    assert(oslo.run({ FOL_BIN, table.unpack(argv) }).ok, "fol run failed")
  end,
}
make.alias("r", "run")

make.recipe{
  name = "test",
  desc = "the suite",
  deps = { "bridge" },
  run = function()
    run_fol({ "code", "test" })
  end,
}
make.alias("t", "test")

make.recipe{
  name = "check",
  desc = "typecheck and verify proofs without building",
  deps = { "bridge" },
  run = function()
    run_fol({ "code", "check" })
  end,
}
make.alias("vet", "check")

make.recipe{
  name = "fmt",
  desc = "format the sources",
  run = function()
    for _, path in ipairs(fol_sources()) do
      run_fol({ "tool", "format", path })
    end
  end,
}

make.recipe{
  name = "fmt-check",
  desc = "fail if anything is unformatted",
  run = function()
    local tmp = oslo.run{ "mktemp", "-d", capture = true }
    assert(tmp.ok, "mktemp failed")
    local dir = (tmp.out or ""):match("^%s*(.-)%s*$")
    local dirty = {}
    for i, path in ipairs(fol_sources()) do
      local copy = dir .. "/" .. tostring(i) .. ".fol"
      sh.cp(path, copy)
      local res = run_fol({ "tool", "format", copy }, { capture = true })
      if not res.ok or (res.out or ""):find("changed=true", 1, true) then
        dirty[#dirty + 1] = path
      end
    end
    sh.rm("-rf", dir)
    assert(#dirty == 0, "unformatted files: " .. table.concat(dirty, ", "))
  end,
}

make.recipe{
  name = "clean",
  desc = "remove every build output",
  run = function()
    oslo.run{ FOL_BIN, "tool", "clean" }
    sh.rm("-rf", ".fol", NAME, BRIDGE_SO, BRIDGE_IMPL_SO)
  end,
}

make.recipe{ name = "compile", desc = "clean, then build", deps = { "clean", "build" } }
make.alias("c", "compile")

make.recipe{
  name = "install",
  desc = "put the binary and webkit bridge in $PREFIX",
  deps = { "build" },
  run = function()
    sh.install("-d", PREFIX .. "/bin")
    sh.install("-m", "0755", ".fol/install/bin/" .. NAME, PREFIX .. "/bin/" .. NAME)
    sh.install("-d", PREFIX .. "/lib/surf")
    sh.install("-m", "0755", BRIDGE_SO, PREFIX .. "/lib/surf/libsurf_webkit.so")
    sh.install("-m", "0755", BRIDGE_IMPL_SO, PREFIX .. "/lib/surf/libsurf_webkit_impl.so")
    print("installed -> " .. PREFIX .. "/bin/" .. NAME)
    print("installed -> " .. PREFIX .. "/lib/surf/libsurf_webkit.so")
    print("installed -> " .. PREFIX .. "/lib/surf/libsurf_webkit_impl.so")
  end,
}

make.recipe{
  name = "uninstall",
  desc = "take it back out of $PREFIX",
  run = function()
    sh.rm("-f", PREFIX .. "/bin/" .. NAME)
    sh.rm("-f", PREFIX .. "/lib/surf/libsurf_webkit.so")
    sh.rm("-f", PREFIX .. "/lib/surf/libsurf_webkit_impl.so")
  end,
}

make.recipe{ name = "verify", desc = "the whole local gate", deps = { "fmt-check", "check", "test" } }
make.alias("v", "verify")
