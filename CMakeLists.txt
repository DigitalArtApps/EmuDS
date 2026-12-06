cmake_minimum_required(VERSION 3.22.1)
project(emuds_core C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Directorio raíz del código nativo MelonDS
set(MELONDS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/melonds/src)
set(LIBRETRO_DIR ${MELONDS_DIR}/libretro)
set(LIBRETRO_COMMON_DIR ${LIBRETRO_DIR}/libretro-common)

# Flags de optimización extrema NDK Clang con NEON SIMD, LTO e Inlining Oculto para ARM64
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -flto=thin -ffast-math -ftree-vectorize -funroll-loops -fomit-frame-pointer -fstrict-aliasing -funsafe-math-optimizations -fvisibility=hidden -fvisibility-inlines-hidden -w")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O3 -flto=thin -ffast-math -ftree-vectorize -funroll-loops -fomit-frame-pointer -fstrict-aliasing -funsafe-math-optimizations -fvisibility=hidden -w")

# Directivas de preprocesador requeridas para MelonDS en Android
add_compile_definitions(
    __LIBRETRO__
    NDS_LITTLE_ENDIAN
    ANDROID
    HAVE_INTTYPES_H
    HAVE_STDINT_H
    HAVE_OPENGLES
    HAVE_OPENGLES3
    HAVE_THREADS
    STATIC_LINKING=1
    MELONDS_VERSION="0.9.3"
)

# Directorios de cabecera
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${MELONDS_DIR}
    ${LIBRETRO_DIR}
    ${LIBRETRO_COMMON_DIR}/include
    ${MELONDS_DIR}/teakra/include
)

# Fuentes C de MelonDS
set(MELONDS_C_SOURCES
    ${MELONDS_DIR}/xxhash/xxhash.c
    ${MELONDS_DIR}/tiny-AES-c/aes.c
    ${MELONDS_DIR}/fatfs/diskio.c
    ${MELONDS_DIR}/fatfs/ff.c
    ${MELONDS_DIR}/fatfs/ffsystem.c
    ${MELONDS_DIR}/fatfs/ffunicode.c
    ${MELONDS_DIR}/sha1/sha1.c
    ${LIBRETRO_COMMON_DIR}/streams/memory_stream.c
    ${LIBRETRO_COMMON_DIR}/compat/compat_strl.c
    ${LIBRETRO_COMMON_DIR}/compat/fopen_utf8.c
    ${LIBRETRO_COMMON_DIR}/compat/compat_posix_string.c
    ${LIBRETRO_COMMON_DIR}/compat/compat_strcasestr.c
    ${LIBRETRO_COMMON_DIR}/encodings/encoding_utf.c
    ${LIBRETRO_COMMON_DIR}/file/file_path.c
    ${LIBRETRO_COMMON_DIR}/streams/file_stream.c
    ${LIBRETRO_COMMON_DIR}/streams/file_stream_transforms.c
    ${LIBRETRO_COMMON_DIR}/string/stdstring.c
    ${LIBRETRO_COMMON_DIR}/vfs/vfs_implementation.c
    ${LIBRETRO_COMMON_DIR}/rthreads/rthreads.c
    ${LIBRETRO_COMMON_DIR}/rthreads/rsemaphore.c
)

# Fuentes CXX de MelonDS
set(MELONDS_CXX_SOURCES
    ${MELONDS_DIR}/NDS.cpp
    ${MELONDS_DIR}/AREngine.cpp
    ${MELONDS_DIR}/ARCodeFile.cpp
    ${MELONDS_DIR}/ARM.cpp
    ${MELONDS_DIR}/ARMInterpreter.cpp
    ${MELONDS_DIR}/ARMInterpreter_ALU.cpp
    ${MELONDS_DIR}/ARMInterpreter_Branch.cpp
    ${MELONDS_DIR}/ARMInterpreter_LoadStore.cpp
    ${MELONDS_DIR}/CP15.cpp
    ${MELONDS_DIR}/CRC32.cpp
    ${MELONDS_DIR}/DMA.cpp
    ${MELONDS_DIR}/DSi.cpp
    ${MELONDS_DIR}/DSi_AES.cpp
    ${MELONDS_DIR}/DSi_Camera.cpp
    ${MELONDS_DIR}/DSi_DSP.cpp
    ${MELONDS_DIR}/DSi_I2C.cpp
    ${MELONDS_DIR}/DSi_NAND.cpp
    ${MELONDS_DIR}/DSi_NDMA.cpp
    ${MELONDS_DIR}/DSi_NWifi.cpp
    ${MELONDS_DIR}/DSi_SD.cpp
    ${MELONDS_DIR}/DSi_SPI_TSC.cpp
    ${MELONDS_DIR}/DSiCrypto.cpp
    ${MELONDS_DIR}/GBACart.cpp
    ${MELONDS_DIR}/GPU.cpp
    ${MELONDS_DIR}/GPU2D.cpp
    ${MELONDS_DIR}/GPU2D_Soft.cpp
    ${MELONDS_DIR}/GPU3D.cpp
    ${MELONDS_DIR}/GPU3D_Soft.cpp
    ${MELONDS_DIR}/NDSCart.cpp
    ${MELONDS_DIR}/NDSCart_SRAMManager.cpp
    ${MELONDS_DIR}/RTC.cpp
    ${MELONDS_DIR}/Savestate.cpp
    ${MELONDS_DIR}/SPI.cpp
    ${MELONDS_DIR}/SPU.cpp
    ${MELONDS_DIR}/Wifi.cpp
    ${MELONDS_DIR}/WifiAP.cpp

    # Teakra DSP
    ${MELONDS_DIR}/teakra/src/ahbm.cpp
    ${MELONDS_DIR}/teakra/src/apbp.cpp
    ${MELONDS_DIR}/teakra/src/btdmp.cpp
    ${MELONDS_DIR}/teakra/src/disassembler.cpp
    ${MELONDS_DIR}/teakra/src/dma.cpp
    ${MELONDS_DIR}/teakra/src/memory_interface.cpp
    ${MELONDS_DIR}/teakra/src/mmio.cpp
    ${MELONDS_DIR}/teakra/src/parser.cpp
    ${MELONDS_DIR}/teakra/src/processor.cpp
    ${MELONDS_DIR}/teakra/src/teakra.cpp
    ${MELONDS_DIR}/teakra/src/teakra_c.cpp
    ${MELONDS_DIR}/teakra/src/timer.cpp

    # Libretro Frontend
    ${MELONDS_DIR}/frontend/Util_ROM.cpp
    ${MELONDS_DIR}/frontend/Util_Audio.cpp
    ${MELONDS_DIR}/frontend/Util_Video.cpp
    ${LIBRETRO_DIR}/libretro.cpp
    ${LIBRETRO_DIR}/screenlayout.cpp
    ${LIBRETRO_DIR}/input.cpp
    ${LIBRETRO_DIR}/config.cpp
    ${LIBRETRO_DIR}/platform.cpp
    ${LIBRETRO_DIR}/utils.cpp
)

if (ANDROID_ABI STREQUAL "arm64-v8a")
    add_compile_definitions(USE_JIT JIT_ENABLED)
    list(APPEND MELONDS_CXX_SOURCES
        ${MELONDS_DIR}/ARM_InstrInfo.cpp
        ${MELONDS_DIR}/ARMJIT.cpp
        ${MELONDS_DIR}/ARMJIT_Memory.cpp
        ${MELONDS_DIR}/dolphin/CommonFuncs.cpp
        ${MELONDS_DIR}/dolphin/Arm64Emitter.cpp
        ${MELONDS_DIR}/dolphin/MathUtil.cpp
        ${MELONDS_DIR}/ARMJIT_A64/ARMJIT_Compiler.cpp
        ${MELONDS_DIR}/ARMJIT_A64/ARMJIT_ALU.cpp
        ${MELONDS_DIR}/ARMJIT_A64/ARMJIT_LoadStore.cpp
        ${MELONDS_DIR}/ARMJIT_A64/ARMJIT_Branch.cpp
    )
    set(ARM64_ASM_SOURCES ${MELONDS_DIR}/ARMJIT_A64/ARMJIT_Linkage.S)
else()
    set(ARM64_ASM_SOURCES "")
endif()

# Declaración de la librería nativa
add_library(
    desmume
    SHARED
    nativeBridge.cpp
    ${MELONDS_C_SOURCES}
    ${MELONDS_CXX_SOURCES}
    ${ARM64_ASM_SOURCES}
)

# Enlace con librerías nativas del sistema Android
find_library(log-lib log)
find_library(android-lib android)
find_library(aaudio-lib aaudio)
find_library(glesv3-lib GLESv3)
find_library(egl-lib EGL)

target_link_libraries(
    desmume
    ${log-lib}
    ${android-lib}
    ${aaudio-lib}
    ${glesv3-lib}
    ${egl-lib}
)
