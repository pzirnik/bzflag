#!/bin/sh
# Cross-compile BZFlag's third-party libraries for Meta Quest (Android arm64).
# Sources:  android/third_party/<lib>     (see fetch-deps.sh)
# Output:   android/deps/arm64-v8a/{include,lib}
#
# Usage: android/build-deps.sh [lib ...]   (default: all)
set -e

. "$HOME/Android/env.sh"

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/third_party
ABI=arm64-v8a
API=29
PREFIX=$HERE/deps/$ABI
BUILD=$HERE/build-deps/$ABI
NDK=$ANDROID_HOME/ndk/29.0.14206865
CMAKE_BIN=$ANDROID_HOME/cmake/3.31.6/bin
export PATH=$CMAKE_BIN:$PATH
JOBS=$(nproc)

mkdir -p "$PREFIX/include" "$PREFIX/lib" "$BUILD"

# common CMake arguments for the NDK toolchain
cm() {
    name=$1; shift
    src=$1; shift
    cmake -S "$src" -B "$BUILD/$name" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-$API \
        -DANDROID_STL=c++_shared \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" \
        -DCMAKE_PREFIX_PATH="$PREFIX" \
        -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        "$@" > "$BUILD/$name.configure.log"
    cmake --build "$BUILD/$name" -j "$JOBS" > "$BUILD/$name.build.log"
}

build_sdl2() {
    cm SDL2 "$SRC/SDL2" -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF
    cmake --install "$BUILD/SDL2" > /dev/null
}

build_mbedtls() {
    cm mbedtls "$SRC/mbedtls" -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF \
        -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DUSE_STATIC_MBEDTLS_LIBRARY=ON
    cmake --install "$BUILD/mbedtls" > /dev/null
}

build_cares() {
    cm c-ares "$SRC/c-ares" -DCARES_SHARED=OFF -DCARES_STATIC=ON \
        -DCARES_BUILD_TOOLS=OFF -DCARES_BUILD_TESTS=OFF
    cmake --install "$BUILD/c-ares" > /dev/null
}

build_curl() {
    # Android keeps its CA certificates in hashed-directory form here:
    cm curl "$SRC/curl" -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
        -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF \
        -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
        -DCURL_USE_MBEDTLS=ON -DCURL_USE_OPENSSL=OFF \
        -DENABLE_ARES=ON \
        -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=/system/etc/security/cacerts \
        -DCURL_ZLIB=ON -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
        -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_USE_LIBPSL=OFF \
        -DCURL_USE_LIBSSH2=OFF -DCURL_DISABLE_LDAP=ON
    cmake --install "$BUILD/curl" > /dev/null
}

build_gl4es() {
    # shared libGL.so translating OpenGL 1.x/2.x to GLES2; context comes from SDL
    # patches/gl4es-bzflag.patch: plain "libGL.so" name (Android cannot load
    # versioned sonames) and hooks for rendering into OpenXR framebuffers
    if git -C "$SRC/gl4es" apply --check "$HERE/patches/gl4es-bzflag.patch" 2>/dev/null; then
        git -C "$SRC/gl4es" apply "$HERE/patches/gl4es-bzflag.patch"
    fi
    cm gl4es "$SRC/gl4es" -DANDROID=ON -DNOX11=ON -DNOEGL=OFF -DUSE_ANDROID_LOG=OFF
    cp "$SRC/gl4es/lib/libGL.so" "$PREFIX/lib/"
    rm -rf "$PREFIX/include/GL"
    cp -r "$SRC/gl4es/include/GL" "$PREFIX/include/"
    cp "$SRC/gl4es/include/gl4esinit.h" "$PREFIX/include/"
}

build_glu() {
    # only the C parts BZFlag needs (quadrics, mipmaps, tessellator)
    mkdir -p "$BUILD/GLU-src"
    cat > "$BUILD/GLU-src/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.10)
project(GLU C)
file(GLOB SRCS $SRC/GLU/src/libutil/*.c $SRC/GLU/src/libtess/*.c)
list(FILTER SRCS EXCLUDE REGEX "priorityq-heap.c\$")  # #included by priorityq.c
add_library(GLU STATIC \${SRCS})
target_compile_options(GLU PRIVATE -fsigned-char -DLIBRARYBUILD -std=c99 -w)
target_include_directories(GLU PRIVATE $SRC/GLU/include $SRC/GLU/src/include
    $PREFIX/include)
install(TARGETS GLU ARCHIVE DESTINATION lib)
install(FILES $SRC/GLU/include/GL/glu.h DESTINATION include/GL)
EOF
    cm GLU "$BUILD/GLU-src"
    cmake --install "$BUILD/GLU" > /dev/null
}

LIBS=${*:-"sdl2 mbedtls cares curl gl4es glu"}
for lib in $LIBS; do
    printf 'building %-8s ... ' "$lib"
    "build_$lib"
    echo ok
done
echo "installed into $PREFIX"
ls "$PREFIX/lib"

# shared libraries that are packaged into the APK
mkdir -p "$HERE/deps/jniLibs/$ABI"
cp "$PREFIX/lib/libSDL2.so" "$PREFIX/lib/libGL.so" "$HERE/deps/jniLibs/$ABI/"
