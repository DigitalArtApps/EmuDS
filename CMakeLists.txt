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
    retro_init=melonds_retro_init
    retro_deinit=melonds_retro_deinit
    retro_run=melonds_retro_run
    retro_load_game=melonds_retro_load_game
    retro_unload_game=melonds_retro_unload_game
    retro_reset=melonds_retro_reset
    retro_serialize=melonds_retro_serialize
    retro_unserialize=melonds_retro_unserialize
    retro_serialize_size=melonds_retro_serialize_size
    retro_get_system_info=melonds_retro_get_system_info
    retro_get_system_av_info=melonds_retro_get_system_av_info
    retro_set_environment=melonds_retro_set_environment
    retro_set_video_refresh=melonds_retro_set_video_refresh
    retro_set_audio_sample=melonds_retro_set_audio_sample
    retro_set_audio_sample_batch=melonds_retro_set_audio_sample_batch
    retro_set_input_poll=melonds_retro_set_input_poll
    retro_set_input_state=melonds_retro_set_input_state
    retro_opendir=desmume_retro_opendir
    retro_readdir=desmume_retro_readdir
    retro_closedir=desmume_retro_closedir
    retro_dirent_is_dir=desmume_retro_dirent_is_dir
    retro_dirent_get_name=desmume_retro_dirent_get_name
    retro_dirent_error=desmume_retro_dirent_error
    fill_pathname_join_delim_concat=desmume_fill_pathname_join_delim_concat
    fill_pathname_join_delim=desmume_fill_pathname_join_delim
    fill_pathname_join_concat=desmume_fill_pathname_join_concat
    fill_pathname_join_special_ext=desmume_fill_pathname_join_special_ext
    fill_short_pathname_representation=desmume_fill_short_pathname_representation
    path_resolve_realpath=desmume_path_resolve_realpath
    memstream_open=desmume_memstream_open
    memstream_read=desmume_memstream_read
    memstream_write=desmume_memstream_write
    memstream_seek=desmume_memstream_seek
    memstream_pos=desmume_memstream_pos
    RFILE_MODE_READ_TEXT=1
)

# Directorio raíz del código nativo DeSmuME 2015 (Motor Secundario Acelerado)
set(DESMUME_DIR ${CMAKE_CURRENT_SOURCE_DIR}/desmume)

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
elseif (ANDROID_ABI STREQUAL "armeabi-v7a")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mfpu=neon -mfloat-abi=softfp -ftree-vectorize -O3 -ffast-math -funroll-loops")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -mfpu=neon -mfloat-abi=softfp -ftree-vectorize -O3 -ffast-math -funroll-loops")
    set(ARM64_ASM_SOURCES "")
else()
    set(ARM64_ASM_SOURCES "")
endif()

# Fuentes C de DeSmuME 2015
set(DESMUME_C_SOURCES
    ${DESMUME_DIR}/common.c
    ${DESMUME_DIR}/version.c
    ${DESMUME_DIR}/utils/dlditool.c
    ${DESMUME_DIR}/libretro-common/memmap/memalign.c
    ${DESMUME_DIR}/libretro-common/file/retro_dirent.c
    ${DESMUME_DIR}/utils/libfat/cache.c
    ${DESMUME_DIR}/utils/libfat/directory.c
    ${DESMUME_DIR}/utils/libfat/disc.c
    ${DESMUME_DIR}/utils/libfat/fatdir.c
    ${DESMUME_DIR}/utils/libfat/fatfile.c
    ${DESMUME_DIR}/utils/libfat/file_allocation_table.c
    ${DESMUME_DIR}/utils/libfat/filetime.c
    ${DESMUME_DIR}/utils/libfat/libfat.c
    ${DESMUME_DIR}/utils/libfat/libfat_public_api.c
    ${DESMUME_DIR}/utils/libfat/lock.c
    ${DESMUME_DIR}/utils/libfat/partition.c
)

# Fuentes CXX de DeSmuME 2015
set(DESMUME_CXX_SOURCES
    ${DESMUME_DIR}/NDSSystem.cpp
    ${DESMUME_DIR}/MMU.cpp
    ${DESMUME_DIR}/GPU.cpp
    ${DESMUME_DIR}/SPU.cpp
    ${DESMUME_DIR}/mic.cpp
    ${DESMUME_DIR}/armcpu.cpp
    ${DESMUME_DIR}/arm_instructions.cpp
    ${DESMUME_DIR}/thumb_instructions.cpp
    ${DESMUME_DIR}/gfx3d.cpp
    ${DESMUME_DIR}/rasterize.cpp
    ${DESMUME_DIR}/bios.cpp
    ${DESMUME_DIR}/FIFO.cpp
    ${DESMUME_DIR}/mc.cpp
    ${DESMUME_DIR}/rtc.cpp
    ${DESMUME_DIR}/wifi.cpp
    ${DESMUME_DIR}/path.cpp
    ${DESMUME_DIR}/saves.cpp
    ${DESMUME_DIR}/slot1.cpp
    ${DESMUME_DIR}/slot2.cpp
    ${DESMUME_DIR}/cheatSystem.cpp
    ${DESMUME_DIR}/cp15.cpp
    ${DESMUME_DIR}/matrix.cpp
    ${DESMUME_DIR}/texcache.cpp
    ${DESMUME_DIR}/firmware.cpp
    ${DESMUME_DIR}/debug.cpp
    ${DESMUME_DIR}/driver.cpp
    ${DESMUME_DIR}/emufile.cpp
    ${DESMUME_DIR}/encrypt.cpp
    ${DESMUME_DIR}/readwrite.cpp
    ${DESMUME_DIR}/render3D.cpp
    ${DESMUME_DIR}/Disassembler.cpp
    ${DESMUME_DIR}/utils/task.cpp
    ${DESMUME_DIR}/utils/vfat.cpp
    ${DESMUME_DIR}/utils/emufat.cpp
    ${DESMUME_DIR}/utils/fsnitro.cpp
    ${DESMUME_DIR}/utils/xstring.cpp
    ${DESMUME_DIR}/utils/datetime.cpp
    ${DESMUME_DIR}/utils/advanscene.cpp
    ${DESMUME_DIR}/utils/decrypt/crc.cpp
    ${DESMUME_DIR}/utils/decrypt/header.cpp
    ${DESMUME_DIR}/utils/decrypt/decrypt.cpp
    ${DESMUME_DIR}/addons/slot1_none.cpp
    ${DESMUME_DIR}/addons/slot1_r4.cpp
    ${DESMUME_DIR}/addons/slot1_retail_auto.cpp
    ${DESMUME_DIR}/addons/slot1_retail_mcrom.cpp
    ${DESMUME_DIR}/addons/slot1_retail_mcrom_debug.cpp
    ${DESMUME_DIR}/addons/slot1_retail_nand.cpp
    ${DESMUME_DIR}/addons/slot1comp_protocol.cpp
    ${DESMUME_DIR}/addons/slot1comp_rom.cpp
    ${DESMUME_DIR}/addons/slot1comp_mc.cpp
    ${DESMUME_DIR}/addons/slot2_auto.cpp
    ${DESMUME_DIR}/addons/slot2_gbagame.cpp
    ${DESMUME_DIR}/addons/slot2_mpcf.cpp
    ${DESMUME_DIR}/addons/slot2_none.cpp
    ${DESMUME_DIR}/addons/slot2_passme.cpp
    ${DESMUME_DIR}/addons/slot2_rumblepak.cpp
    ${DESMUME_DIR}/addons/slot2_guitarGrip.cpp
    ${DESMUME_DIR}/addons/slot2_expMemory.cpp
    ${DESMUME_DIR}/addons/slot2_piano.cpp
    ${DESMUME_DIR}/addons/slot2_paddle.cpp
    ${DESMUME_DIR}/libretro/libretro.cpp
    ${DESMUME_DIR}/libretro/scrc32.cpp
)

# Declaración de la librería nativa
add_library(
    emuds_core
    SHARED
    nativeBridge.cpp
    ${MELONDS_C_SOURCES}
    ${MELONDS_CXX_SOURCES}
    ${DESMUME_C_SOURCES}
    ${DESMUME_CXX_SOURCES}
    ${ARM64_ASM_SOURCES}
)

target_include_directories(
    emuds_core
    PRIVATE
    ${DESMUME_DIR}
    ${DESMUME_DIR}/libretro
    ${DESMUME_DIR}/libretro-common/include
)

# Enlace con librerías nativas del sistema Android
find_library(log-lib log)
find_library(android-lib android)
find_library(aaudio-lib aaudio)
find_library(glesv3-lib GLESv3)
find_library(egl-lib EGL)

target_link_libraries(
    emuds_core
    ${log-lib}
    ${android-lib}
    ${aaudio-lib}
    ${glesv3-lib}
    ${egl-lib}
)
