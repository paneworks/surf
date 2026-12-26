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
        version = builtins.head (builtins.match
          ''.*build\.meta\(\{[[:space:]]*name[[:space:]]*=[[:space:]]*"surf",[[:space:]]*version[[:space:]]*=[[:space:]]*"([^"]+)".*''
          (builtins.readFile ./build.fol));

        src = lib.fileset.toSource {
          root = ./.;
          fileset = lib.fileset.unions [
            ./build.fol
            ./binds.fol
            ./native/surf_webkit.h
            ./native/surf_webkit_impl.h
            ./native/surf_webkit_internal.h
            ./native/surf_webkit_loader.h
            ./native/surf_webkit_rt.c
            ./native/surf_webkit_signals.c
            ./native/surf_webkit_client.c
            ./native/surf_webkit_view.c
            ./native/surf_webkit_settings.c
            ./native/surf_webkit_ui.c
            ./native/surf_webkit_omnibar.c
            ./native/surf_webkit_loader.c
            ./native/surf_webkit_loader_ui.c
            ./src
            ./test
            (lib.fileset.maybeMissing ./init.lua)
            (lib.fileset.maybeMissing ./README.md)
            (lib.fileset.maybeMissing ./LICENSE)
          ];
        };

        runtimeLibs = with pkgs; [
          gtk3
          webkitgtk_4_1
          gcr_3
          glib
          glib-networking
          wayland
          gst_all_1.gstreamer
          gst_all_1.gst-plugins-base
          gst_all_1.gst-plugins-good
          gst_all_1.gst-plugins-bad
          gst_all_1.gst-plugins-ugly
          gst_all_1.gst-libav
        ];

        buildLibs = with pkgs; [
          gtk3
          webkitgtk_4_1
          gcr_3
          glib
          glib-networking
          wayland
          gst_all_1.gstreamer
          gst_all_1.gst-plugins-base
          gst_all_1.gst-plugins-good
          gst_all_1.gst-plugins-bad
          gst_all_1.gst-plugins-ugly
          gst_all_1.gst-libav
        ];

        gstPluginPath = lib.makeSearchPath "lib/gstreamer-1.0" (map lib.getLib (with pkgs.gst_all_1; [
          gstreamer
          gst-plugins-base
          gst-plugins-good
          gst-plugins-bad
          gst-plugins-ugly
          gst-libav
        ]));

        gioModulesPath = "${pkgs.glib-networking}/lib/gio/modules";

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
          buildInputs = buildLibs;
          disallowedReferences = [ folPkg ];

          dontConfigure = true;

          buildPhase = ''
            runHook preBuild
            export HOME="$TMPDIR/home"
            mkdir -p "$HOME"
            cc -shared -fPIC -O2 -Wall -Wextra -Wno-deprecated-declarations \
              -DGCR_API_SUBJECT_TO_CHANGE \
              -Wl,-soname,libsurf_webkit_impl.so \
              $(pkg-config --cflags gtk+-3.0 webkit2gtk-4.1 gcr-3) \
              native/surf_webkit_rt.c \
              native/surf_webkit_signals.c \
              native/surf_webkit_client.c \
              native/surf_webkit_view.c \
              native/surf_webkit_settings.c \
              native/surf_webkit_ui.c \
              native/surf_webkit_omnibar.c \
              -o native/libsurf_webkit_impl.so \
              $(pkg-config --libs gtk+-3.0 webkit2gtk-4.1 gcr-3)
            cc -shared -fPIC -O2 -Wall -Wextra \
              -Wl,-soname,libsurf_webkit.so \
              native/surf_webkit_loader.c \
              native/surf_webkit_loader_ui.c \
              -o native/libsurf_webkit.so \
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
            install -Dm755 native/libsurf_webkit.so "$out/lib/surf/libsurf_webkit.so"
            install -Dm755 native/libsurf_webkit_impl.so "$out/lib/surf/libsurf_webkit_impl.so"
            if [ -f init.lua ]; then
              install -Dm644 init.lua "$out/share/surf/init.lua"
            fi
            makeWrapper "$out/bin/.surf-unwrapped" "$out/bin/surf" \
              --argv0 surf \
              --prefix PATH : "${lib.makeBinPath [ pkgs.sqlite ]}" \
              --prefix GIO_EXTRA_MODULES : "${gioModulesPath}" \
              --prefix GST_PLUGIN_SYSTEM_PATH_1_0 : "${gstPluginPath}" \
              --prefix LD_LIBRARY_PATH : "$out/lib/surf:${lib.makeLibraryPath runtimeLibs}"
            runHook postInstall
          '';

          postFixup = ''
            patchelf --set-interpreter "$(cat "$NIX_CC/nix-support/dynamic-linker")" "$out/bin/.surf-unwrapped"
            patchelf --set-rpath "$out/lib/surf:/run/opengl-driver/lib:${lib.makeLibraryPath (runtimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" "$out/bin/.surf-unwrapped"
            patchelf --set-rpath "$out/lib/surf:${lib.makeLibraryPath [ pkgs.glibc ]}" "$out/lib/surf/libsurf_webkit.so"
            impl_rpath="$(patchelf --print-rpath "$out/lib/surf/libsurf_webkit_impl.so")"
            patchelf --set-rpath "/run/opengl-driver/lib:$impl_rpath:${lib.makeLibraryPath (runtimeLibs ++ [ pkgs.glibc pkgs.stdenv.cc.cc.lib ])}" "$out/lib/surf/libsurf_webkit_impl.so"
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
            description = "Wayland-first WebKit2GTK browser written in FOL";
            license = lib.licenses.mit;
            mainProgram = "surf";
            platforms = [ "x86_64-linux" ];
          };
        };

        surfApp = {
          type = "app";
          program = "${surf}/bin/surf";
          meta.description = "Run surf";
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
          inherit surf;
          default = surf;
        };
        apps = {
          surf = surfApp;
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
          LD_LIBRARY_PATH = lib.makeLibraryPath runtimeLibs;
        };
      }
    );
}
