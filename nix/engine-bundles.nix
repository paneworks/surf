{
  pkgs,
  lib,
  src,
  version,
  wpewebkit,
  cefProprietary,
  coreRuntimeLibs,
}:

let
  gstPkgs = with pkgs.gst_all_1; [
    gstreamer
    gst-plugins-base
    gst-plugins-good
    gst-plugins-bad
    gst-plugins-ugly
    gst-libav
  ];

  wpeRuntimeLibs = coreRuntimeLibs ++ [
    wpewebkit
    pkgs.glib-networking
    pkgs.libsoup_3
  ] ++ gstPkgs;

  engineWpe = pkgs.stdenv.mkDerivation {
    pname = "surf-engine-wpe";
    version = wpewebkit.version;
    inherit src;

    nativeBuildInputs = [ pkgs.pkg-config pkgs.patchelf ];
    buildInputs = wpeRuntimeLibs;
    dontConfigure = true;

    buildPhase = ''
      runHook preBuild
      cc -shared -fPIC -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -Wl,-soname,libengine_wpe.so \
        $(pkg-config --cflags wpe-webkit-2.0 wpe-platform-2.0 libsoup-3.0 gbm libdrm epoxy) \
        native/wpe_display.c \
        native/wpe_rt.c \
        native/wpe_signals.c \
        native/wpe_view.c \
        native/wpe_view_ops.c \
        native/wpe_settings.c \
        native/wpe_content.c \
        -o native/libengine_wpe.so \
        $(pkg-config --libs wpe-webkit-2.0 wpe-platform-2.0 libsoup-3.0 gbm libdrm epoxy)
      runHook postBuild
    '';

    installPhase = ''
      runHook preInstall
      install -Dm755 native/libengine_wpe.so "$out/libengine_wpe.so"
      mkdir -p "$out/libexec" "$out/lib/gio" "$out/lib/gstreamer-1.0"
      ln -sfn "${wpewebkit}/libexec/wpe-webkit-2.0" "$out/libexec/wpe-webkit-2.0"
      ln -sfn "${pkgs.glib-networking}/lib/gio/modules" "$out/lib/gio/modules"
      for p in ${lib.concatMapStringsSep " " (p: "${lib.getLib p}/lib/gstreamer-1.0") gstPkgs}; do
        if [ -d "$p" ]; then
          for f in "$p"/*.so; do
            [ -e "$f" ] && ln -sfn "$f" "$out/lib/gstreamer-1.0/$(basename "$f")"
          done
        fi
      done
      cat > "$out/engine.json" <<EOF
      {
        "name": "wpe",
        "version": "${wpewebkit.version}",
        "abi": 1,
        "desc": "WPEWebKit (Wayland DMA-BUF, lightweight)"
      }
      EOF
      runHook postInstall
    '';

    postFixup = ''
      wpe_rpath="$(patchelf --print-rpath "$out/libengine_wpe.so")"
      patchelf --set-rpath "\$ORIGIN/lib:/run/opengl-driver/lib:$wpe_rpath:${lib.makeLibraryPath (wpeRuntimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" \
        "$out/libengine_wpe.so"
    '';

    meta = {
      description = "WPEWebKit runtime plugin for surf";
      platforms = [ "x86_64-linux" ];
    };
  };

  mkEngineCef = lib.makeOverridable (
    { proprietaryCodecs ? true }:
    let
      cefPkg = if proprietaryCodecs then cefProprietary else pkgs.cef-binary;
    in
    pkgs.stdenv.mkDerivation {
      pname = if proprietaryCodecs then "surf-engine-cef" else "surf-engine-cef-oss";
      version = cefPkg.version;
      inherit src;

      nativeBuildInputs = [ pkgs.patchelf ];
      buildInputs = coreRuntimeLibs ++ [ cefPkg pkgs.widevine-cdm ];
      dontConfigure = true;

      buildPhase = ''
        runHook preBuild
        cc -std=c11 -shared -fPIC -O2 -Wall -Wextra \
          -Wl,-soname,libengine_cef.so \
          -I"${cefPkg}" \
          native/cef_rt.c \
          native/cef_handlers.c \
          native/cef_view.c \
          -o native/libengine_cef.so \
          -L"${cefPkg}/Release" -Wl,--allow-shlib-undefined -lcef -lpthread -lm
        cc -std=c11 -O2 -fno-stack-protector -Wall -Wextra \
          -I"${cefPkg}" \
          native/cef_helper.c \
          -o native/surf-cef-helper \
          -L"${cefPkg}/Release" -Wl,--allow-shlib-undefined -lcef -lpthread -lm
        runHook postBuild
      '';

      installPhase = ''
        runHook preInstall
        install -Dm755 native/libengine_cef.so "$out/libengine_cef.so"
        install -Dm755 native/surf-cef-helper "$out/cef/surf-cef-helper"
        for f in "${cefPkg}/Release/"* "${cefPkg}/Resources/"*; do
          ln -sfn "$f" "$out/cef/$(basename "$f")"
        done
        ln -sfn "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm" "$out/cef/WidevineCdm"
        cat > "$out/engine.json" <<EOF
        {
          "name": "cef",
          "version": "${cefPkg.version}",
          "abi": 1,
          "desc": "Chromium CEF (${if proprietaryCodecs then "H.264/AAC + Widevine DRM" else "open-source codecs + Widevine"})"
        }
        EOF
        runHook postInstall
      '';

      postFixup = ''
        cef_rpath="\$ORIGIN/cef:\$ORIGIN/lib:${cefPkg}/Release:/run/opengl-driver/lib:${lib.makeLibraryPath (coreRuntimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}"
        helper_rpath="\$ORIGIN:\$ORIGIN/../lib:${cefPkg}/Release:/run/opengl-driver/lib:${lib.makeLibraryPath (coreRuntimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}"
        patchelf --set-rpath "$cef_rpath" "$out/libengine_cef.so"
        patchelf --set-interpreter "$(cat "$NIX_CC/nix-support/dynamic-linker")" "$out/cef/surf-cef-helper"
        patchelf --set-rpath "$helper_rpath" "$out/cef/surf-cef-helper"
      '';

      meta = {
        description = "Chromium CEF runtime plugin for surf";
        platforms = [ "x86_64-linux" ];
      };
    }
  );

  engineCef = mkEngineCef { proprietaryCodecs = true; };

  engineBundleWpe = pkgs.runCommand "surf-engine-bundle-wpe-${wpewebkit.version}" {
    nativeBuildInputs = [ pkgs.gnutar pkgs.zstd pkgs.coreutils ];
  } ''
    mkdir -p "$out" "$TMPDIR/wpe"
    cp -aL "${engineWpe}/libengine_wpe.so" "$TMPDIR/wpe/"
    cp -aL "${engineWpe}/engine.json" "$TMPDIR/wpe/"
    cp -aL "${engineWpe}/libexec" "$TMPDIR/wpe/"
    mkdir -p "$TMPDIR/wpe/lib/gio" "$TMPDIR/wpe/lib/gstreamer-1.0"
    cp -aL "${wpewebkit}/lib/libWPEWebKit-2.0.so"* "$TMPDIR/wpe/lib/"
    cp -aL "${engineWpe}/lib/gio/modules" "$TMPDIR/wpe/lib/gio/"
    cp -aL "${engineWpe}/lib/gstreamer-1.0/." "$TMPDIR/wpe/lib/gstreamer-1.0/"
    chmod -R u+w "$TMPDIR/wpe"
    tar --zstd -cf "$out/surf-engine-wpe-linux-x86_64.tar.zst" -C "$TMPDIR/wpe" .
    (cd "$out" && sha256sum surf-engine-wpe-linux-x86_64.tar.zst > surf-engine-wpe-linux-x86_64.tar.zst.sha256)
  '';

  engineBundleCef = pkgs.runCommand "surf-engine-bundle-cef-${engineCef.version}" {
    nativeBuildInputs = [ pkgs.gnutar pkgs.zstd pkgs.coreutils ];
  } ''
    mkdir -p "$out" "$TMPDIR/cef"
    cp -aL "${engineCef}/libengine_cef.so" "$TMPDIR/cef/"
    cp -aL "${engineCef}/engine.json" "$TMPDIR/cef/"
    cp -aL "${engineCef}/cef" "$TMPDIR/cef/"
    chmod -R u+w "$TMPDIR/cef"
    tar --zstd -cf "$out/surf-engine-cef-linux-x86_64.tar.zst" -C "$TMPDIR/cef" .
    (cd "$out" && sha256sum surf-engine-cef-linux-x86_64.tar.zst > surf-engine-cef-linux-x86_64.tar.zst.sha256)
  '';

  enginesManifest = pkgs.runCommand "surf-engines-manifest-${version}" {
    nativeBuildInputs = [ pkgs.coreutils ];
  } ''
    mkdir -p "$out"
    wpe_sha="$(awk '{print $1}' "${engineBundleWpe}/surf-engine-wpe-linux-x86_64.tar.zst.sha256")"
    cef_sha="$(awk '{print $1}' "${engineBundleCef}/surf-engine-cef-linux-x86_64.tar.zst.sha256")"
    wpe_mb=$(( ( $(stat -c%s "${engineBundleWpe}/surf-engine-wpe-linux-x86_64.tar.zst") + 524288 ) / 1048576 ))
    cef_mb=$(( ( $(stat -c%s "${engineBundleCef}/surf-engine-cef-linux-x86_64.tar.zst") + 524288 ) / 1048576 ))
    cat > "$out/engines.json" <<EOF
    {
      "surf_version": "${version}",
      "abi": 1,
      "engines": [
        {
          "name": "wpe",
          "version": "${wpewebkit.version}",
          "abi": 1,
          "sha256": "$wpe_sha",
          "size_mb": $wpe_mb,
          "url": "https://github.com/bresilla/surf/releases/latest/download/surf-engine-wpe-linux-x86_64.tar.zst",
          "desc": "WPEWebKit (Wayland DMA-BUF, lightweight)",
          "status": "available"
        },
        {
          "name": "cef",
          "version": "${engineCef.version}",
          "abi": 1,
          "sha256": "$cef_sha",
          "size_mb": $cef_mb,
          "url": "https://github.com/bresilla/surf/releases/latest/download/surf-engine-cef-linux-x86_64.tar.zst",
          "desc": "Chromium CEF (H.264/AAC + Widevine DRM)",
          "status": "available"
        },
        {
          "name": "servo",
          "version": "0.0.0",
          "abi": 1,
          "sha256": "",
          "size_mb": 0,
          "url": "",
          "desc": "Servo Rust web engine (planned plugin)",
          "status": "planned"
        },
        {
          "name": "ladybird",
          "version": "0.0.0",
          "abi": 1,
          "sha256": "",
          "size_mb": 0,
          "url": "",
          "desc": "Ladybird web engine (planned plugin)",
          "status": "planned"
        }
      ]
    }
    EOF
  '';
in
{
  inherit
    engineWpe
    engineCef
    mkEngineCef
    engineBundleWpe
    engineBundleCef
    enginesManifest
    wpeRuntimeLibs
    ;
}
