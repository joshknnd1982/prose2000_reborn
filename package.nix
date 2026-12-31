# Prose 2000 for Speech Dispatcher, on NixOS and Sona Linux.
#
#   nix-build -E 'with import <nixpkgs> { config.allowUnfree = true; }; callPackage ./package.nix { }'
#
# What it installs:
#   bin/sd_prose2000               the Speech Dispatcher module (linux/)
#   bin/prose2000-say       says a text without Speech Dispatcher
#   bin/prose2000-voice-setup   adds the voice to your own Speech Dispatcher
#   bin/prose2000-settings  the engine's own settings
# nixos-module.nix adds the voice for everybody on a computer.
#
# License: this repository gives no license for the engine, which was rebuilt
# from a commercial program or carries data from one (README.md), so the
# package says "unfree". The files in linux/ are under the MIT license.
{ lib, stdenv, python3, coreutils, pipewire, cmake }:

stdenv.mkDerivation {
  pname = "prose2000-speechd";
  version = "1.0.0";
  src = lib.cleanSource ./.;

  nativeBuildInputs = [ python3 cmake ];
  dontConfigure = true;

  buildPhase = ''
    runHook preBuild
    cmake -S src -B build -DCMAKE_BUILD_TYPE=Release -DPROSE_SAMPLES=OFF
    cmake --build build -j$NIX_BUILD_CORES --target prose_static
    $CC -std=gnu11 -O2 -Wall -Wextra -Ilinux -Isrc/include -DPROSE_STATIC -o sd_prose2000 \
      linux/sd_engine.c linux/adapter.c -Wl,--start-group $(find build -name '*.a') -Wl,--end-group -lpthread -lm
    runHook postBuild
  '';

  doCheck = true;
  checkPhase = ''
    runHook preCheck
    python3 linux/test_module.py ./sd_prose2000
    runHook postCheck
  '';

  installPhase = ''
    runHook preInstall
    install -Dm755 sd_prose2000 $out/bin/sd_prose2000
    mkdir -p $out/libexec/speech-dispatcher-modules
    ln -s $out/bin/sd_prose2000 $out/libexec/speech-dispatcher-modules/sd_prose2000
    install -Dm644 linux/prose2000.conf $out/etc/speech-dispatcher/modules/prose2000.conf
    for f in say settings voice-setup; do
      substitute linux/$f.sh $out/bin/prose2000-$f \
        --subst-var-by shell ${stdenv.shell} --subst-var out \
        --subst-var-by coreutils ${coreutils} \
        --subst-var-by module prose2000 --subst-var-by command prose2000 \
        --subst-var-by title "Prose 2000"
      chmod 755 $out/bin/prose2000-$f
    done
    mkdir -p $out/share/applications
    substitute linux/voice-setup.desktop $out/share/applications/prose2000-voice-setup.desktop \
      --subst-var-by command prose2000 --subst-var-by title "Prose 2000"
    runHook postInstall
  '';

  passthru.speechdModules = [ "prose2000" ];

  meta = {
    description = "Speech Plus Prose 2000, firmware 3.4.1 with three voices and firmware 1.1, for Speech Dispatcher";
    homepage = "https://github.com/joshknnd1982/prose2000_reborn";
    license = lib.licenses.unfree;
    platforms = [ "x86_64-linux" ];
    mainProgram = "prose2000-say";
  };
}
