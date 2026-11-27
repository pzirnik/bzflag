#!/bin/sh
# Download the third-party sources used by the Android/Quest build.
set -e
cd "$(dirname "$0")"
mkdir -p third_party && cd third_party

get() {  # dir url ref
    [ -d "$1" ] && { echo "$1: already present"; return; }
    git clone -q --depth 1 -b "$3" "$2" "$1" 2>/dev/null || {
        git clone -q "$2" "$1" && git -C "$1" checkout -q "$3"; }
    echo "$1: $3"
}

get SDL2    https://github.com/libsdl-org/SDL.git     release-2.32.10
get c-ares  https://github.com/c-ares/c-ares.git      v1.34.9
get curl    https://github.com/curl/curl.git          curl-8_23_0
get mbedtls https://github.com/Mbed-TLS/mbedtls.git   v3.6.8
git -C mbedtls submodule update -q --init --depth 1
get gl4es   https://github.com/ptitSeb/gl4es.git      8b1a3da5d2
get GLU     https://github.com/ptitSeb/GLU.git        2fed2bda2b
