{
  description = "surf Wayland-first browser in FOL";

  nixConfig = {
    extra-substituters = [ "https://cache.bresilla.com/bresilla" ];
    extra-trusted-public-keys = [
      "bresilla:zsecaZYIrjCJQS4AuGPmEVU5PRkiMmB/Mds3KaCzTvE="
    ];
  };

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs?rev=81aaf405385a4a2b475fa9983647adf5e057f87b";
    flake-utils.url = "github:numtide/flake-utils";
    nixgl.url = "github:nix-community/nixGL";
    fol.url = "github:fol-lang/fol/v0.8.0";
    luna = {
      url = "github:fol-libs/luna?rev=2e7d75a9921b50b01e9f171b851d6fa10fc1db6b";
      flake = false;
    };
  };

  outputs =
    { nixpkgs, flake-utils, nixgl, fol, luna, ... }:
    flake-utils.lib.eachSystem [ "x86_64-linux" ] (
      system:
      let
        overlays = [
          (final: prev: {
            xorg = prev.xorg // {
              libX11 = final.libx11;
              libxcb = final.libxcb;
              libxshmfence = final.libxshmfence;
            };
          })
        ];

        pkgs = import nixpkgs {
          inherit system overlays;
          config = {
            allowUnfree = true;
            nvidia.acceptLicense = true;
          };
        };

        lib = pkgs.lib;
        folPkg = fol.packages.${system}.default;
        wpewebkit = pkgs.callPackage ./nix/wpewebkit.nix { };
        cefProprietary = pkgs.callPackage ./nix/cef-proprietary.nix { };
        version = builtins.head (builtins.match
          ''.*build\.meta\(\{[[:space:]]*name[[:space:]]*=[[:space:]]*"surf",[[:space:]]*version[[:space:]]*=[[:space:]]*"([^"]+)".*''
          (builtins.readFile ./build.fol));

        src = lib.fileset.toSource {
          root = ./.;
          fileset = lib.fileset.unions [
            ./build.fol
            ./binds.fol
            ./nix
            ./native/engine.h
            ./native/engine_vtable.h
            ./native/engine_loader.h
            ./native/engine_loader.c
            ./native/engine_loader_ops.c
            ./native/wpe_internal.h
            ./native/wpe_display.c
            ./native/wpe_rt.c
            ./native/wpe_signals.c
            ./native/wpe_view.c
            ./native/wpe_view_ops.c
            ./native/wpe_settings.c
            ./native/wpe_content.c
            ./native/cef_internal.h
            ./native/cef_rt.c
            ./native/cef_handlers.c
            ./native/cef_view.c
            ./native/cef_helper.c
            ./native/sandbox.h
            ./native/sandbox_loader.c
            ./native/sandbox_landlock.c
            ./native/sandbox_seccomp.c
            ./src
            ./test
            (lib.fileset.maybeMissing ./init.lua)
            (lib.fileset.maybeMissing ./README.md)
            (lib.fileset.maybeMissing ./LICENSE)
          ];
        };

        runtimeLibs = with pkgs; [
          wpewebkit
          libxkbcommon
          libgbm
          libdrm
          libGL
          mesa
          freetype
          fontconfig
          libepoxy
          libseccomp
          glib
          glib-networking
          libsoup_3
          wayland
          gst_all_1.gstreamer
          gst_all_1.gst-plugins-base
          gst_all_1.gst-plugins-good
          gst_all_1.gst-plugins-bad
          gst_all_1.gst-plugins-ugly
          gst_all_1.gst-libav
        ];

        buildLibs = runtimeLibs ++ [ pkgs.cef-binary pkgs.widevine-cdm ];

        gstPluginPath = lib.makeSearchPath "lib/gstreamer-1.0" (map lib.getLib (with pkgs.gst_all_1; [
          gstreamer
          gst-plugins-base
          gst-plugins-good
          gst-plugins-bad
          gst-plugins-ugly
          gst-libav
        ]));

        gioModulesPath = "${pkgs.glib-networking}/lib/gio/modules";

        mkSurf = lib.makeOverridable (
          { proprietaryCodecs ? false }:
          let
            cefPkg = if proprietaryCodecs then cefProprietary else pkgs.cef-binary;
            pkgBuildLibs = runtimeLibs ++ [ cefPkg pkgs.widevine-cdm ];
          in
          pkgs.stdenv.mkDerivation {
            pname = if proprietaryCodecs then "surf-proprietary" else "surf";
            inherit version src;

            nativeBuildInputs = [
              folPkg
              pkgs.pkg-config
              pkgs.patchelf
              pkgs.makeWrapper
              pkgs.removeReferencesTo
            ];
            buildInputs = pkgBuildLibs;
            disallowedReferences = [ folPkg ];

            dontConfigure = true;

            buildPhase = ''
              runHook preBuild
              export HOME="$TMPDIR/home"
              mkdir -p "$HOME"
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
              cc -shared -fPIC -O2 -Wall -Wextra \
                -Wl,-soname,libengine.so \
                native/engine_loader.c \
                native/engine_loader_ops.c \
                -o native/libengine.so \
                -Wl,--as-needed -ldl
              cc -shared -fPIC -O2 -Wall -Wextra \
                -Wl,-soname,libsandbox.so \
                $(pkg-config --cflags libseccomp) \
                native/sandbox_loader.c \
                native/sandbox_landlock.c \
                native/sandbox_seccomp.c \
                -o native/libsandbox.so \
                $(pkg-config --libs libseccomp) \
                -Wl,--as-needed -ldl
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
              cp -r ${luna} "$TMPDIR/luna"
              chmod -R u+w "$TMPDIR/luna"
              awk -v luna_t="$TMPDIR/luna" '
                /alias = "luna",/ { dep = "luna" }
                dep != "" && /source = "git",/ { sub(/source = "git",/, "source = \"loc\",") }
                dep == "luna" && /target = / { sub(/target = "[^"]*",/, "target = \"" luna_t "\",") }
                dep != "" && /version = / { next }
                dep != "" && /\}\);/ { dep = "" }
                { print }
              ' build.fol > build.fol.tmp
              mv build.fol.tmp build.fol
              fol code --profile release build
              runHook postBuild
            '';

            doCheck = true;
            checkPhase = ''
              runHook preCheck
              fol code test
              runHook postCheck
            '';

            installPhase = ''
              runHook preInstall
              install -Dm755 .fol/install/bin/surf "$out/bin/.surf-unwrapped"
              install -Dm755 native/libengine.so "$out/lib/surf/libengine.so"
              install -Dm755 native/libengine_wpe.so "$out/lib/surf/libengine_wpe.so"
              install -Dm755 native/libengine_cef.so "$out/lib/surf/libengine_cef.so"
              install -Dm755 native/surf-cef-helper "$out/lib/surf/cef/surf-cef-helper"
              install -Dm755 native/libsandbox.so "$out/lib/surf/libsandbox.so"
              for f in "${cefPkg}/Release/"* "${cefPkg}/Resources/"*; do
                ln -sfn "$f" "$out/lib/surf/cef/$(basename "$f")"
              done
              ln -sfn "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm" "$out/lib/surf/cef/WidevineCdm"
              ln -sfn "${cefPkg}/Resources/icudtl.dat" "$out/bin/icudtl.dat"
              ln -sfn "${cefPkg}/Release/v8_context_snapshot.bin" "$out/bin/v8_context_snapshot.bin"
              ln -sfn "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm" "$out/bin/WidevineCdm"
              if [ -f init.lua ]; then
                install -Dm644 init.lua "$out/share/surf/init.lua"
              fi
              makeWrapper "$out/bin/.surf-unwrapped" "$out/bin/surf" \
                --argv0 surf \
                --prefix PATH : "${lib.makeBinPath [ pkgs.sqlite pkgs.fontconfig pkgs.bubblewrap pkgs.passt ]}" \
                --prefix GIO_EXTRA_MODULES : "${gioModulesPath}" \
                --prefix GST_PLUGIN_SYSTEM_PATH_1_0 : "${gstPluginPath}" \
                --prefix LD_LIBRARY_PATH : "$out/lib/surf:${lib.makeLibraryPath runtimeLibs}:/run/opengl-driver/lib" \
                --set-default SURF_ENGINE_DIR "$out/lib/surf" \
                --set-default SURF_SANDBOX_DIR "$out/lib/surf" \
                --set-default SURF_CEF_DIR "${cefPkg}" \
                --set-default SURF_WIDEVINE_DIR "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm"
              runHook postInstall
            '';

            postFixup = ''
              patchelf --set-interpreter "$(cat "$NIX_CC/nix-support/dynamic-linker")" "$out/bin/.surf-unwrapped"
              patchelf --set-rpath "$out/lib/surf:/run/opengl-driver/lib:${lib.makeLibraryPath (runtimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" "$out/bin/.surf-unwrapped"
              patchelf --set-rpath "$out/lib/surf:${lib.makeLibraryPath [ pkgs.glibc ]}" "$out/lib/surf/libengine.so"
              patchelf --set-rpath "$out/lib/surf:${lib.makeLibraryPath [ pkgs.libseccomp pkgs.glibc ]}" "$out/lib/surf/libsandbox.so"
              wpe_rpath="$(patchelf --print-rpath "$out/lib/surf/libengine_wpe.so")"
              patchelf --set-rpath "/run/opengl-driver/lib:$wpe_rpath:${lib.makeLibraryPath (runtimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" "$out/lib/surf/libengine_wpe.so"
              cef_rpath="$out/lib/surf:$out/lib/surf/cef:${cefPkg}/Release:/run/opengl-driver/lib:${lib.makeLibraryPath (runtimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}"
              patchelf --set-rpath "$cef_rpath" "$out/lib/surf/libengine_cef.so"
              patchelf --set-interpreter "$(cat "$NIX_CC/nix-support/dynamic-linker")" "$out/lib/surf/cef/surf-cef-helper"
              patchelf --set-rpath "$cef_rpath" "$out/lib/surf/cef/surf-cef-helper"
              remove-references-to -t "${folPkg}" "$out/bin/.surf-unwrapped"
            '';

            doInstallCheck = true;
            installCheckPhase = ''
              runHook preInstallCheck
              interp="$(patchelf --print-interpreter "$out/bin/.surf-unwrapped")"
              expected_interp="$(cat "$NIX_CC/nix-support/dynamic-linker")"
              test "$interp" = "$expected_interp"
              rpath="$(patchelf --print-rpath "$out/bin/.surf-unwrapped")"
              echo "$rpath" | grep -q "${pkgs.glibc}/lib"
              "$out/bin/surf" --version | grep -q "${version}"
              "$out/bin/surf" --help > /dev/null
              "$out/bin/surf" +validate-config -c "$out/share/surf/init.lua"
              runHook postInstallCheck
            '';

            meta = {
              description = "Wayland-first browser written in FOL";
              license = lib.licenses.mit;
              mainProgram = "surf";
              platforms = [ "x86_64-linux" ];
            };
          }
        );

        surf = mkSurf { proprietaryCodecs = false; };
        surf-proprietary = mkSurf { proprietaryCodecs = true; };

        surfApp = {
          type = "app";
          program = "${surf}/bin/surf";
          meta.description = "Run surf";
        };
        surfProprietaryApp = {
          type = "app";
          program = "${surf-proprietary}/bin/surf";
          meta.description = "Run surf with proprietary CEF codecs";
        };

        nvidiaVersion = builtins.getEnv "NVIDIA_VERSION";
        hasNvidia = nvidiaVersion != "";

        nixglPkgs = import "${nixgl}/default.nix" ({
          inherit pkgs;
        } // pkgs.lib.optionalAttrs hasNvidia {
          inherit nvidiaVersion;
          nvidiaHash = null;
        });

        nixGLTarget =
          if hasNvidia
          then "${nixglPkgs.nixGLNvidia}/bin/nixGLNvidia-${nvidiaVersion}"
          else "${nixglPkgs.nixGLIntel}/bin/nixGLIntel";
        nixVulkanTarget =
          if hasNvidia
          then "${nixglPkgs.nixVulkanNvidia}/bin/nixVulkanNvidia-${nvidiaVersion}"
          else "${nixglPkgs.nixVulkanIntel}/bin/nixVulkanIntel";

        nixGLAlias = pkgs.runCommand "nixGL" { } ''
          mkdir -p $out/bin
          ln -s ${nixGLTarget} $out/bin/nixGL
        '';
        nixVulkanAlias = pkgs.runCommand "nixVulkan" { } ''
          mkdir -p $out/bin
          ln -s ${nixVulkanTarget} $out/bin/nixVulkan
        '';
      in
      {
        packages = {
          inherit surf surf-proprietary wpewebkit;
          default = surf;
        };
        apps = {
          surf = surfApp;
          surf-proprietary = surfProprietaryApp;
          default = surfApp;
        };
        checks = { inherit surf; };

        devShells.default = pkgs.mkShell {
          packages = [
            folPkg
            pkgs.git-cliff
            pkgs.clang
            pkgs.mold
            pkgs.patchelf
            pkgs.makeWrapper
            pkgs.pkg-config
            pkgs.sqlite
            pkgs.fontconfig
            pkgs.bubblewrap
            pkgs.passt

            nixGLAlias
            nixVulkanAlias
            nixglPkgs.nixGLIntel
            nixglPkgs.nixVulkanIntel
          ] ++ pkgs.lib.optionals hasNvidia [
            nixglPkgs.nixGLNvidia
            nixglPkgs.nixVulkanNvidia
          ] ++ buildLibs;

          GIO_EXTRA_MODULES = gioModulesPath;
          GST_PLUGIN_SYSTEM_PATH_1_0 = gstPluginPath;
          SURF_CEF_DIR = "${pkgs.cef-binary}";
          SURF_WIDEVINE_DIR = "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm";
          LD_LIBRARY_PATH = lib.makeLibraryPath runtimeLibs;
        };
      }
    );
}
