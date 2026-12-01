# BZFlag client for Android / Meta Quest.
# Third-party libraries are prebuilt by build-deps.sh into deps/<abi>.
cmake_minimum_required(VERSION 3.22)
project(bzflag_quest LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(BZ ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(DEPS ${CMAKE_CURRENT_SOURCE_DIR}/deps/${ANDROID_ABI})
set(BZ_DATA_DIR "/data/data/org.bzflag.quest/files/data")

# ---- prebuilt dependencies -------------------------------------------------
add_library(SDL2 SHARED IMPORTED)
set_target_properties(SDL2 PROPERTIES IMPORTED_LOCATION ${DEPS}/lib/libSDL2.so)
add_library(gl4es SHARED IMPORTED)
set_target_properties(gl4es PROPERTIES IMPORTED_LOCATION ${DEPS}/lib/libGL.so)
foreach(lib GLU curl cares mbedtls mbedx509 mbedcrypto everest p256m)
    add_library(${lib} STATIC IMPORTED)
    set_target_properties(${lib} PROPERTIES IMPORTED_LOCATION ${DEPS}/lib/lib${lib}.a)
endforeach()

# ---- BZFlag sources ---------------------------------------------------------
set(BZ_DIRS common net game obstacle geometry geometry/models/tank scene ogl 3D
            mediafile platform date bzflag)
set(BZ_SOURCES)
foreach(d ${BZ_DIRS})
    file(GLOB s CONFIGURE_DEPENDS ${BZ}/src/${d}/*.cxx)
    list(APPEND BZ_SOURCES ${s})
endforeach()
# not part of the SDL2 client build
list(FILTER BZ_SOURCES EXCLUDE REGEX "/(OggAudioFile|NewMedia|MacDataPath)\\.cxx$")

# OpenXR loader (Khronos, from the Gradle prefab package)
find_package(OpenXR REQUIRED CONFIG)

add_library(bzflag SHARED ${BZ_SOURCES} app/src/main/cpp/android_glue.cxx)

target_include_directories(bzflag PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/config       # bzf_android_config.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include      # GL/glew.h stub
    ${BZ}/include
    ${BZ}/src/bzflag
    ${DEPS}/include)

target_compile_definitions(bzflag PRIVATE
    INSTALL_DATA_DIR="${BZ_DATA_DIR}"
    CURL_STATICLIB
    CARES_STATICLIB
    HAVE_CONFIG_H
    HAVE_OPENXR
    # development aids only in debug builds (e.g. robots in the join menu)
    $<$<CONFIG:Debug>:BZ_VR_DEVEL>)

target_compile_options(bzflag PRIVATE
    -fsigned-char
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated-declarations>)

target_link_libraries(bzflag
    SDL2 gl4es GLU OpenXR::openxr_loader EGL
    curl mbedtls mbedx509 mbedcrypto everest p256m cares
    z log android m dl)
