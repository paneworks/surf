{
  cef-binary,
  fetchurl,
}:

let
  version = "158.0.7";
  gitRevision = "8900448";
  chromiumVersion = "158.0.8127.108";
  tag = "${version}%2Bg${gitRevision}%2Bchromium-${chromiumVersion}";
in
cef-binary.overrideAttrs (old: {
  pname = "cef-binary-proprietary";
  inherit version;

  src = fetchurl {
    url = "https://github.com/anomalyco/cef-builds/releases/download/${tag}/cef_binary_${tag}_linux64_minimal.tar.bz2";
    sha256 = "660cb52d5e8436c417173f503ef0ad0ebbb68bac2bd95da28665da672d2d6ff8";
  };

  installPhase = builtins.replaceStrings
    [ "Release/libEGL.so" "Release/libGLESv2.so" ]
    [ "Release/libEGL.so || true" "Release/libGLESv2.so || true" ]
    old.installPhase;

  meta = cef-binary.meta // {
    description = "CEF binary distribution built with proprietary codecs (H.264/AAC) and Widevine enabled";
    homepage = "https://github.com/anomalyco/cef-builds";
  };
})
