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

        coreRuntimeLibs = with pkgs; [
          libxkbcommon
          libgbm
          libdrm
          libGL
          mesa
          fontconfig
          libepoxy
          libseccomp
          glib
          wayland
        ];

        bundles = import ./nix/engine-bundles.nix {
          inherit pkgs lib src version wpewebkit cefProprietary coreRuntimeLibs;
        };

        # Minimal ~3 MB core binary with pluggable runtime engine loader (no engine bundled).
        surf = pkgs.stdenv.mkDerivation {
          pname = "surf";
          inherit version src;

          nativeBuildInputs = [
            folPkg
            pkgs.pkg-config
            pkgs.patchelf
            pkgs.makeWrapper
            pkgs.removeReferencesTo
          ];
          buildInputs = coreRuntimeLibs;
          disallowedReferences = [ folPkg ];

          dontConfigure = true;

          buildPhase = ''
            runHook preBuild
            export HOME="$TMPDIR/home"
            mkdir -p "$HOME"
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
            install -Dm755 native/libsandbox.so "$out/lib/surf/libsandbox.so"
            if [ -f init.lua ]; then
              install -Dm644 init.lua "$out/share/surf/init.lua"
            fi
            makeWrapper "$out/bin/.surf-unwrapped" "$out/bin/surf" \
              --argv0 surf \
              --prefix PATH : "${lib.makeBinPath [
                pkgs.curl
                pkgs.gnutar
                pkgs.zstd
                pkgs.coreutils
                pkgs.gawk
                pkgs.findutils
                pkgs.patchelf
                pkgs.sqlite
                pkgs.fontconfig
                pkgs.bubblewrap
                pkgs.passt
              ]}" \
              --prefix LD_LIBRARY_PATH : "$out/lib/surf:${lib.makeLibraryPath coreRuntimeLibs}:/run/opengl-driver/lib" \
              --set-default SURF_SANDBOX_DIR "$out/lib/surf"
            runHook postInstall
          '';

          postFixup = ''
            patchelf --set-interpreter "$(cat "$NIX_CC/nix-support/dynamic-linker")" "$out/bin/.surf-unwrapped"
            patchelf --set-rpath "$out/lib/surf:/run/opengl-driver/lib:${lib.makeLibraryPath (coreRuntimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" "$out/bin/.surf-unwrapped"
            patchelf --set-rpath "$out/lib/surf:${lib.makeLibraryPath [ pkgs.glibc ]}" "$out/lib/surf/libengine.so"
            patchelf --set-rpath "$out/lib/surf:${lib.makeLibraryPath [ pkgs.libseccomp pkgs.glibc ]}" "$out/lib/surf/libsandbox.so"
            remove-references-to -t "${folPkg}" "$out/bin/.surf-unwrapped"
          '';

          doInstallCheck = true;
          installCheckPhase = ''
            runHook preInstallCheck
            interp="$(patchelf --print-interpreter "$out/bin/.surf-unwrapped")"
            expected_interp="$(cat "$NIX_CC/nix-support/dynamic-linker")"
            test "$interp" = "$expected_interp"
            "$out/bin/surf" --version | grep -q "${version}"
            "$out/bin/surf" --help > /dev/null
            "$out/bin/surf" engine list > /dev/null
            "$out/bin/surf" +validate-config -c "$out/share/surf/init.lua"
            runHook postInstallCheck
          '';

          meta = {
            description = "Wayland-first browser written in FOL with pluggable engines";
            license = lib.licenses.mit;
            mainProgram = "surf";
            platforms = [ "x86_64-linux" ];
          };
        };

        wrapWithEngines =
          { name, engines, defaultEngine ? "" }:
          pkgs.runCommand "${name}-${version}" {
            nativeBuildInputs = [ pkgs.makeWrapper ];
            meta = surf.meta;
          } ''
            mkdir -p "$out/bin" "$out/lib/surf/engines" "$out/share"
            ln -sfn "${surf}/share/surf" "$out/share/surf"
            ${lib.concatMapStringsSep "\n" (e: ''
              ln -sfn "${e.pkg}" "$out/lib/surf/engines/${e.name}"
            '') engines}
            makeWrapper "${surf}/bin/surf" "$out/bin/surf" \
              --set-default SURF_ENGINE_DIR "$out/lib/surf/engines" \
              ${lib.optionalString (defaultEngine != "") ''--set-default SURF_ENGINE "${defaultEngine}"''}
          '';

        surf-wpe = wrapWithEngines {
          name = "surf-wpe";
          engines = [ { name = "wpe"; pkg = bundles.engineWpe; } ];
          defaultEngine = "wpe";
        };

        surf-cef = lib.makeOverridable (
          { proprietaryCodecs ? true }:
          wrapWithEngines {
            name = if proprietaryCodecs then "surf-cef" else "surf-cef-oss";
            engines = [
              { name = "cef"; pkg = bundles.mkEngineCef { inherit proprietaryCodecs; }; }
            ];
            defaultEngine = "cef";
          }
        ) { proprietaryCodecs = true; };

        surf-full = lib.makeOverridable (
          { proprietaryCodecs ? true }:
          wrapWithEngines {
            name = "surf-full";
            engines = [
              { name = "wpe"; pkg = bundles.engineWpe; }
              { name = "cef"; pkg = bundles.mkEngineCef { inherit proprietaryCodecs; }; }
            ];
            defaultEngine = "wpe";
          }
        ) { proprietaryCodecs = true; };

        mkApp = pkg: desc: {
          type = "app";
          program = "${pkg}/bin/surf";
          meta.description = desc;
        };

        gstPluginPath = lib.makeSearchPath "lib/gstreamer-1.0" (map lib.getLib (with pkgs.gst_all_1; [
          gstreamer
          gst-plugins-base
          gst-plugins-good
          gst-plugins-bad
          gst-plugins-ugly
          gst-libav
        ]));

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
          inherit surf surf-wpe surf-cef surf-full wpewebkit;
          engine-wpe = bundles.engineWpe;
          engine-cef = bundles.engineCef;
          engine-bundle-wpe = bundles.engineBundleWpe;
          engine-bundle-cef = bundles.engineBundleCef;
          engines-manifest = bundles.enginesManifest;
          default = surf;
        };
        apps = {
          surf = mkApp surf "Run surf (core)";
          surf-wpe = mkApp surf-wpe "Run surf with WPEWebKit";
          surf-cef = mkApp surf-cef "Run surf with CEF + Widevine";
          surf-full = mkApp surf-full "Run surf with WPE + CEF";
          default = mkApp surf "Run surf";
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
            pkgs.curl
            pkgs.gnutar
            pkgs.zstd
            pkgs.sqlite
            pkgs.fontconfig
            pkgs.bubblewrap
            pkgs.passt
            cefProprietary
            pkgs.widevine-cdm

            nixGLAlias
            nixVulkanAlias
            nixglPkgs.nixGLIntel
            nixglPkgs.nixVulkanIntel
          ] ++ pkgs.lib.optionals hasNvidia [
            nixglPkgs.nixGLNvidia
            nixglPkgs.nixVulkanNvidia
          ] ++ bundles.wpeRuntimeLibs;

          GIO_EXTRA_MODULES = "${pkgs.glib-networking}/lib/gio/modules";
          GST_PLUGIN_SYSTEM_PATH_1_0 = gstPluginPath;
          SURF_CEF_DIR = "${cefProprietary}";
          SURF_WIDEVINE_DIR = "${pkgs.widevine-cdm}/share/google/chrome/WidevineCdm";
          LD_LIBRARY_PATH = lib.makeLibraryPath bundles.wpeRuntimeLibs;
        };
      }
    );
}
