{
  lib,
  clangStdenv,
  fetchurl,
  replaceVars,
  addDriverRunpath,
  bison,
  cmake,
  gettext,
  gperf,
  ninja,
  perl,
  pkg-config,
  python3,
  ruby,
  glib,
  unifdef,
  wayland-scanner,
  bubblewrap,
  xdg-dbus-proxy,
  enchant,
  expat,
  fontconfig,
  freetype,
  gnutls,
  gst_all_1,
  harfbuzzFull,
  hyphen,
  icu,
  lcms2,
  libGL,
  libavif,
  libbacktrace,
  libdrm,
  libepoxy,
  libgbm,
  libgcrypt,
  libgpg-error,
  libintl,
  libjpeg,
  libjxl,
  libpng,
  libpthread-stubs,
  libseccomp,
  libsoup_3,
  libsysprof-capture,
  libtasn1,
  libwebp,
  libxkbcommon,
  libxml2,
  libxslt,
  nettle,
  p11-kit,
  sqlite,
  systemdLibs,
  wayland,
  wayland-protocols,
  woff2,
  zlib,
}:

clangStdenv.mkDerivation (finalAttrs: {
  pname = "wpewebkit";
  version = "2.54.6";

  outputs = [
    "out"
    "dev"
  ];

  src = fetchurl {
    url = "https://wpewebkit.org/releases/wpewebkit-${finalAttrs.version}.tar.xz";
    hash = "sha256-TxM2R0DJ+y1Ab7g49dA2nPx+noA3/uX0Kzxyg6w2/8s=";
  };

  patches = [
    (replaceVars ./fix-bubblewrap-paths.patch {
      inherit (builtins) storeDir;
      inherit (addDriverRunpath) driverLink;
    })
  ];

  nativeBuildInputs = [
    bison
    cmake
    gettext
    gperf
    ninja
    perl
    perl.pkgs.FileCopyRecursive
    pkg-config
    python3
    ruby
    glib
    unifdef
    wayland-scanner
  ];

  buildInputs = [
    enchant
    expat
    fontconfig
    freetype
    gnutls
    gst_all_1.gstreamer
    gst_all_1.gst-plugins-base
    gst_all_1.gst-plugins-bad
    harfbuzzFull
    hyphen
    icu
    lcms2
    libGL
    libavif
    libbacktrace
    libdrm
    libepoxy
    libgbm
    libgcrypt
    libgpg-error
    libintl
    libjpeg
    libjxl
    libpng
    libpthread-stubs
    libseccomp
    libsysprof-capture
    libtasn1
    libwebp
    libxkbcommon
    libxml2
    libxslt
    nettle
    p11-kit
    sqlite
    systemdLibs
    wayland
    wayland-protocols
    woff2
    zlib
  ];

  propagatedBuildInputs = [
    glib
    libsoup_3
  ];

  cmakeFlags = [
    "-DPORT=WPE"
    "-DCMAKE_BUILD_TYPE=Release"
    "-DENABLE_WPE_1_1_API=OFF"
    "-DENABLE_WPE_PLATFORM=ON"
    "-DENABLE_WPE_PLATFORM_HEADLESS=ON"
    "-DENABLE_WPE_PLATFORM_WAYLAND=ON"
    "-DENABLE_WPE_PLATFORM_DRM=OFF"
    "-DENABLE_WPE_LEGACY_API=OFF"
    "-DENABLE_DOCUMENTATION=OFF"
    "-DENABLE_INTROSPECTION=OFF"
    "-DENABLE_WEBDRIVER=OFF"
    "-DENABLE_SPEECH_SYNTHESIS=OFF"
    "-DUSE_FLITE=OFF"
    "-DENABLE_GAMEPAD=OFF"
    "-DUSE_ATK=OFF"
    "-DUSE_LIBSECRET=OFF"
    "-DENABLE_MINIBROWSER=OFF"
    "-DBWRAP_EXECUTABLE=${lib.getExe bubblewrap}"
    "-DDBUS_PROXY_EXECUTABLE=${lib.getExe xdg-dbus-proxy}"
  ];

  env.NIX_CFLAGS_COMPILE = "-g0";

  postPatch = ''
    patchShebangs .
  '';

  meta = {
    description = "WebKit WPE 2.0 web rendering engine with WPEPlatform";
    homepage = "https://wpewebkit.org/";
    license = lib.licenses.bsd2;
    platforms = lib.platforms.linux;
  };
})
