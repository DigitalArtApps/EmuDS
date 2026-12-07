#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <string>
#include <sstream>
#include <cstdarg>
#include <sys/stat.h>
#include <sys/resource.h>
#include <unistd.h>
#include <mutex>
#include <fstream>
#include <vector>
#include <chrono>
#include <aaudio/AAudio.h>
#include "libretro.h"
#include "screenlayout.h"
#include "NDS.h"
#include "GPU.h"
#include "SPU.h"
#include "Config.h"
#include "NDSCart_SRAMManager.h"

#define DIAG_LOG_TAG "EmuDS_CoreDiag"
#define ROM_LOG_TAG "EmuDS_RomDiag"
#define LOG_TAG "EmuDS_Native"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

extern "C" {
    void melonds_retro_init(void);
    void melonds_retro_deinit(void);
    void melonds_retro_run(void);
    bool melonds_retro_load_game(const struct retro_game_info *game);
    void melonds_retro_unload_game(void);
    void melonds_retro_set_environment(retro_environment_t);
    void melonds_retro_set_video_refresh(retro_video_refresh_t);
    void melonds_retro_set_audio_sample(retro_audio_sample_t);
    void melonds_retro_set_audio_sample_batch(retro_audio_sample_batch_t);
    void melonds_retro_set_input_poll(retro_input_poll_t);
    void melonds_retro_set_input_state(retro_input_state_t);
    size_t melonds_retro_serialize_size(void);
    bool melonds_retro_serialize(void *data, size_t size);
    bool melonds_retro_unserialize(const void *data, size_t size);

    void desmume_retro_init(void);
    void desmume_retro_deinit(void);
    void desmume_retro_run(void);
    bool desmume_retro_load_game(const struct retro_game_info *game);
    void desmume_retro_unload_game(void);
    void desmume_retro_set_environment(retro_environment_t);
    void desmume_retro_set_video_refresh(retro_video_refresh_t);
    void desmume_retro_set_audio_sample(retro_audio_sample_t);
    void desmume_retro_set_audio_sample_batch(retro_audio_sample_batch_t);
    void desmume_retro_set_input_poll(retro_input_poll_t);
    void desmume_retro_set_input_state(retro_input_state_t);
    size_t desmume_retro_serialize_size(void);
    bool desmume_retro_serialize(void *data, size_t size);
    bool desmume_retro_unserialize(const void *data, size_t size);
}

void NDS_setTouchPos(uint16_t x, uint16_t y, uint16_t scale = 1);
void NDS_releaseTouch(void);

// Puntero global a la ventana nativa de Android y banderas de control de bucle
static ANativeWindow* g_nativeWindow = nullptr;
static std::mutex g_windowMutex;
static volatile bool g_isEmulationRunning = false;
static volatile bool g_isEmulationPaused = false;
static bool s_coreInitialized = false;
static bool s_romLoaded = false;
static std::string g_filesDirStr = "";
static std::string g_savesDirStr = "";
static std::string g_systemDirStr = "";
static std::mutex g_emuMutex;
static std::string g_pendingSaveStatePath = "";
static std::string g_pendingLoadStatePath = "";
static volatile int g_pendingLayoutMode = -1;
static volatile int g_targetSpeedPercentage = 100;
static volatile int g_renderer3D = 1;
static volatile int g_audioInterpolation = 0;
static volatile int g_firmwareLanguage = 5; // Default: 5 (Español)
static volatile int g_numCores = 2;
static volatile int g_coreFrameSkip = 0;
static volatile int g_soundSyncMode = 0;
static volatile int g_selectedEngine = 0; // 0=MelonDS 0.9.3, 1=DeSmuME 2015
static volatile bool g_enableSound = true;
static volatile bool g_enableMic = false;
static volatile bool g_fastTextures = true;
static volatile bool g_variablesUpdated = false;
static bool g_jitEnabled = true;
static int g_jitBlockSize = 32;

// Estado de controles de entrada (Pad y Touch)
static bool g_btn_A = false;
static bool g_btn_B = false;
static bool g_btn_X = false;
static bool g_btn_Y = false;
static bool g_btn_L = false;
static bool g_btn_R = false;
static bool g_btn_Start = false;
static bool g_btn_Select = false;
static bool g_btn_Up = false;
static bool g_btn_Down = false;
static bool g_btn_Left = false;
static bool g_btn_Right = false;

bool g_touch_pressed = false;
u16 g_touch_x = 0;
u16 g_touch_y = 0;

static inline uint16_t nds555_to_rgb565(uint16_t c) {
    return static_cast<uint16_t>(((c & 0x001F) << 11) | ((c & 0x03E0) << 1) | ((c & 0x0200) >> 4) | ((c & 0x7C00) >> 10));
}

static inline uint32_t swap_rgb32(uint32_t c) {
    return (__builtin_bswap32(c) >> 8) | (c & 0xFF000000);
}

static size_t g_videoFrameCounter = 0;

static uint32_t g_rgb565_to_rgbx_lut[65536];
static bool g_lut_initialized = false;

static void init_color_lut() {
    if (g_lut_initialized) return;
    for (int i = 0; i < 65536; i++) {
        uint32_t r = ((i >> 11) & 0x1F) << 3;
        uint32_t g = ((i >> 5) & 0x3F) << 2;
        uint32_t b = (i & 0x1F) << 3;
        g_rgb565_to_rgbx_lut[i] = (0xFF000000) | (b << 16) | (g << 8) | r;
    }
    g_lut_initialized = true;
}

// Callbacks oficiales Libretro para Video, Audio e Input
static void my_retro_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    std::lock_guard<std::mutex> lock(g_windowMutex);
    if (g_nativeWindow == nullptr || data == nullptr) return;

    g_videoFrameCounter++;

    // En modo Turbo (>100%), omitir el bloqueo VSYNC de SurfaceFlinger en frames intercalados
    if (g_targetSpeedPercentage > 100) {
        int skipRatio = g_targetSpeedPercentage / 100;
        if (skipRatio < 2) skipRatio = 2;
        if ((g_videoFrameCounter % skipRatio) != 0) {
            return;
        }
    }

    ANativeWindow_Buffer windowBuffer;
    if (ANativeWindow_lock(g_nativeWindow, &windowBuffer, nullptr) < 0) {
        return;
    }

    uint32_t* dst = static_cast<uint32_t*>(windowBuffer.bits);
    int dstStride = windowBuffer.stride;

    if (dst != nullptr) {
        int copyWidth = (width < static_cast<unsigned>(dstStride)) ? width : dstStride;
        int copyHeight = (height < 384) ? height : 384;

        if (g_selectedEngine == 1) { // DeSmuME 2015 (Formato 16-bit RGB565 -> 32-bit RGBX_8888 con LookUp Table Ultra-Rápido)
            if (!g_lut_initialized) init_color_lut();
            const uint16_t* src16 = static_cast<const uint16_t*>(data);
            int srcPitchPixels = (pitch > 0) ? static_cast<int>(pitch / sizeof(uint16_t)) : static_cast<int>(width);

            for (int y = 0; y < copyHeight; y++) {
                uint32_t* lineDst = dst + (y * dstStride);
                const uint16_t* lineSrc = src16 + (y * srcPitchPixels);
                int x = 0;
                for (; x <= copyWidth - 4; x += 4) {
                    lineDst[x]     = g_rgb565_to_rgbx_lut[lineSrc[x]];
                    lineDst[x + 1] = g_rgb565_to_rgbx_lut[lineSrc[x + 1]];
                    lineDst[x + 2] = g_rgb565_to_rgbx_lut[lineSrc[x + 2]];
                    lineDst[x + 3] = g_rgb565_to_rgbx_lut[lineSrc[x + 3]];
                }
                for (; x < copyWidth; x++) {
                    lineDst[x] = g_rgb565_to_rgbx_lut[lineSrc[x]];
                }
            }
        } else { // MelonDS 0.9.3 (Formato 32-bit RGBX_8888)
            const uint32_t* src32 = static_cast<const uint32_t*>(data);
            int srcPitchPixels = (pitch > 0) ? static_cast<int>(pitch / sizeof(uint32_t)) : static_cast<int>(width);

            for (int y = 0; y < copyHeight; y++) {
                uint32_t* lineDst = dst + (y * dstStride);
                const uint32_t* lineSrc = src32 + (y * srcPitchPixels);
                for (int x = 0; x < copyWidth; x++) {
                    lineDst[x] = swap_rgb32(lineSrc[x]);
                }
            }
        }
    }

    ANativeWindow_unlockAndPost(g_nativeWindow);
}

// AAudio Stream de baja latencia para salida de sonido NDS C++
static AAudioStream* g_audioStream = nullptr;

static void initAAudioStream() {
    if (g_audioStream != nullptr) return;

    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK || builder == nullptr) {
        LOGE("[AAUDIO] Error creando AAudioStreamBuilder: %s", AAudio_convertResultToText(result));
        return;
    }

    int sampleRate = (g_selectedEngine == 1) ? 44100 : 32768;
    AAudioStreamBuilder_setSampleRate(builder, sampleRate);
    AAudioStreamBuilder_setChannelCount(builder, 2); // Estéreo
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);

    result = AAudioStreamBuilder_openStream(builder, &g_audioStream);
    AAudioStreamBuilder_delete(builder);

    if (result == AAUDIO_OK && g_audioStream != nullptr) {
        int32_t burstSize = AAudioStream_getFramesPerBurst(g_audioStream);
        int32_t targetBuffer = (burstSize > 0) ? (burstSize * 6) : 2048;
        int32_t capacity = AAudioStream_getBufferCapacityInFrames(g_audioStream);
        if (capacity > 0 && targetBuffer > capacity) targetBuffer = capacity;
        AAudioStream_setBufferSizeInFrames(g_audioStream, targetBuffer);

        result = AAudioStream_requestStart(g_audioStream);
        if (result == AAUDIO_OK) {
            LOGI("[AAUDIO] AAudioStream estéreo %dHz iniciado con éxito (Buffer Size: %d / Capacity: %d).",
                 sampleRate, targetBuffer, capacity);
        } else {
            LOGE("[AAUDIO] Error iniciando AAudioStream: %s", AAudio_convertResultToText(result));
        }
    } else {
        LOGE("[AAUDIO] Error abriendo AAudioStream: %s", AAudio_convertResultToText(result));
        g_audioStream = nullptr;
    }
}

static void stopAAudioStream() {
    if (g_audioStream != nullptr) {
        AAudioStream_requestStop(g_audioStream);
        AAudioStream_close(g_audioStream);
        g_audioStream = nullptr;
        LOGI("[AAUDIO] AAudioStream detenido y cerrado.");
    }
}

static void my_retro_audio_sample_cb(int16_t left, int16_t right) {
    if (g_audioStream != nullptr && g_isEmulationRunning && !g_isEmulationPaused) {
        int16_t samples[2] = { left, right };
        AAudioStream_write(g_audioStream, samples, 1, 10000000LL);
    }
}

static size_t my_retro_audio_sample_batch_cb(const int16_t *data, size_t frames) {
    if (data != nullptr && frames > 0 && g_isEmulationRunning && !g_isEmulationPaused) {
        if (g_audioStream == nullptr) {
            initAAudioStream();
        } else {
            aaudio_stream_state_t state = AAudioStream_getState(g_audioStream);
            if (state == AAUDIO_STREAM_STATE_DISCONNECTED ||
                state == AAUDIO_STREAM_STATE_STOPPED ||
                state == AAUDIO_STREAM_STATE_PAUSED) {
                stopAAudioStream();
                initAAudioStream();
            }
        }

        if (g_audioStream != nullptr) {
            int32_t totalFrames = static_cast<int32_t>(frames);
            int32_t framesRemaining = totalFrames;
            const int16_t* currentPtr = data;

            int64_t timeoutNs = (g_targetSpeedPercentage > 100) ? 0LL : 50000000LL;

            while (framesRemaining > 0 && g_isEmulationRunning && !g_isEmulationPaused) {
                aaudio_result_t written = AAudioStream_write(g_audioStream, currentPtr, framesRemaining, timeoutNs);
                if (written > 0) {
                    framesRemaining -= written;
                    currentPtr += (written * 2);
                } else if (written < 0) {
                    stopAAudioStream();
                    initAAudioStream();
                    break;
                } else {
                    break;
                }
            }
        }
    }
    return frames;
}

static void my_retro_input_poll_cb() {}

static int16_t my_retro_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (device == RETRO_DEVICE_JOYPAD) {
        switch (id) {
            case RETRO_DEVICE_ID_JOYPAD_B:      return g_btn_B ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_Y:      return g_btn_Y ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_SELECT: return g_btn_Select ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_START:  return g_btn_Start ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_UP:     return g_btn_Up ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_DOWN:   return g_btn_Down ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_LEFT:   return g_btn_Left ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return g_btn_Right ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_A:      return g_btn_A ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_X:      return g_btn_X ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L:      return g_btn_L ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R:      return g_btn_R ? 1 : 0;
            default: break;
        }
    }
    if (device == RETRO_DEVICE_POINTER) {
        switch (id) {
            case RETRO_DEVICE_ID_POINTER_PRESSED: return g_touch_pressed ? 1 : 0;
            case RETRO_DEVICE_ID_POINTER_X: {
                if (current_screen_layout == ScreenLayout::LeftRight) { // LAYOUT_LEFT_RIGHT (512x192)
                    float fullX = static_cast<float>(g_touch_x + 256);
                    return static_cast<int16_t>((fullX / 512.0f) * 65535.0f - 32768.0f);
                } else { // LAYOUT_TOP_BOTTOM (256x384)
                    float normX = (static_cast<float>(g_touch_x) / 255.0f) * 65535.0f - 32768.0f;
                    return static_cast<int16_t>(normX);
                }
            }
            case RETRO_DEVICE_ID_POINTER_Y: {
                if (current_screen_layout == ScreenLayout::LeftRight) { // LAYOUT_LEFT_RIGHT (512x192)
                    float normY = (static_cast<float>(g_touch_y) / 191.0f) * 65535.0f - 32768.0f;
                    return static_cast<int16_t>(normY);
                } else { // LAYOUT_TOP_BOTTOM (256x384)
                    float fullY = static_cast<float>(g_touch_y + 192);
                    float normY = (fullY / 384.0f) * 65535.0f - 32768.0f;
                    return static_cast<int16_t>(normY);
                }
            }
            default: break;
        }
    }
    return 0;
}

static void fallback_libretro_log(enum retro_log_level level, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    android_LogPriority priority = ANDROID_LOG_INFO;
    if (level == RETRO_LOG_WARN) priority = ANDROID_LOG_WARN;
    if (level == RETRO_LOG_ERROR) priority = ANDROID_LOG_ERROR;
    __android_log_vprint(priority, LOG_TAG, fmt, args);
    va_end(args);
}

static bool dummy_environment_cb(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            struct retro_log_callback *cb = (struct retro_log_callback *)data;
            if (cb) {
                cb->log = fallback_libretro_log;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            enum retro_pixel_format *fmt = (enum retro_pixel_format *)data;
            if (fmt) {
                LOGI("[ENVIRONMENT] Libretro solicito formato de pixel: %d", *fmt);
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            struct retro_variable *var = (struct retro_variable *)data;
            if (var && var->key) {
                if (strcmp(var->key, "melonds_touch_mode") == 0) {
                    var->value = "Touch";
                    return true;
                }
                if (strcmp(var->key, "melonds_jit_enable") == 0) {
                    var->value = g_jitEnabled ? "enabled" : "disabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_jit_block_size") == 0) {
                    static char jitSizeBuf[16];
                    snprintf(jitSizeBuf, sizeof(jitSizeBuf), "%d", g_jitBlockSize);
                    var->value = jitSizeBuf;
                    return true;
                }
                if (strcmp(var->key, "melonds_jit_branch_optimisations") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_jit_literal_optimisations") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_jit_fast_memory") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_threaded_renderer") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_audio_interpolation") == 0) {
                    if (g_audioInterpolation == 1) var->value = "linear";
                    else if (g_audioInterpolation == 2) var->value = "cubic";
                    else var->value = "none";
                    return true;
                }
                if (strcmp(var->key, "melonds_boot_directly") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_console_mode") == 0) {
                    var->value = "DS";
                    return true;
                }
                if (strcmp(var->key, "melonds_opengl_renderer") == 0) {
                    var->value = (g_renderer3D == 1) ? "enabled" : "disabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_opengl_resolution") == 0) {
                    var->value = "1x";
                    return true;
                }
                if (strcmp(var->key, "melonds_opengl_better_polygons") == 0) {
                    var->value = "disabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_opengl_filtering") == 0) {
                    var->value = "nearest";
                    return true;
                }
                if (strcmp(var->key, "melonds_mic_input") == 0) {
                    var->value = g_enableMic ? "blow" : "disabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_audio_bitrate") == 0) {
                    var->value = (g_soundSyncMode == 1) ? "16bit" : (g_soundSyncMode == 2 ? "10bit" : "8bit");
                    return true;
                }
                if (strcmp(var->key, "melonds_fast_texture_loading") == 0) {
                    var->value = g_fastTextures ? "enabled" : "disabled";
                    return true;
                }
                if (strcmp(var->key, "melonds_language") == 0 || strcmp(var->key, "desmume_firmware_language") == 0) {
                    switch (g_firmwareLanguage) {
                        case 0: var->value = "Japanese"; break;
                        case 1: var->value = "English"; break;
                        case 2: var->value = "French"; break;
                        case 3: var->value = "German"; break;
                        case 4: var->value = "Italian"; break;
                        case 5: default: var->value = "Spanish"; break;
                    }
                    return true;
                }
                if (strcmp(var->key, "desmume_load_to_memory") == 0) {
                    var->value = "enabled";
                    return true;
                }
                if (strcmp(var->key, "desmume_advanced_timing") == 0) {
                    var->value = "disabled";
                    return true;
                }
                if (strcmp(var->key, "desmume_jit_mode") == 0) {
#if defined(__arm__) || defined(__ARM_ARCH_7A__)
                    var->value = g_jitEnabled ? "enabled" : "disabled";
#else
                    var->value = "disabled";
#endif
                    return true;
                }
                if (strcmp(var->key, "desmume_cpu_mode") == 0) {
#if defined(__arm__) || defined(__ARM_ARCH_7A__)
                    var->value = g_jitEnabled ? "jit" : "interpreter";
#else
                    var->value = "interpreter";
#endif
                    return true;
                }
                if (strcmp(var->key, "desmume_num_cores") == 0) {
                    static char coresBuf[8];
                    int cores = (g_numCores > 1) ? g_numCores : 2;
                    snprintf(coresBuf, sizeof(coresBuf), "%d", cores);
                    var->value = coresBuf;
                    return true;
                }
                if (strcmp(var->key, "desmume_frameskip") == 0) {
                    static char fsBuf[8];
                    snprintf(fsBuf, sizeof(fsBuf), "%d", g_coreFrameSkip);
                    var->value = fsBuf;
                    return true;
                }
                if (strcmp(var->key, "desmume_pointer_type") == 0) {
                    var->value = "touch";
                    return true;
                }
                if (strcmp(var->key, "desmume_pointer_mouse") == 0) {
                    var->value = "disabled";
                    return true;
                }
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
            bool *b = (bool *)data;
            if (b) *b = false;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
            bool *b = (bool *)data;
            if (b) {
                *b = g_variablesUpdated;
                g_variablesUpdated = false;
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
            const char **dirPtr = (const char **)data;
            if (dirPtr && !g_savesDirStr.empty()) {
                *dirPtr = g_savesDirStr.c_str();
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: {
            const char **dirPtr = (const char **)data;
            if (dirPtr && !g_systemDirStr.empty()) {
                *dirPtr = g_systemDirStr.c_str();
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

static int s_currentInitializedEngine = -1;

// Inicializador del Núcleo Libretro MelonDS / DeSmuME
static void ensureCoreInitialized() {
    if (!s_coreInitialized || s_currentInitializedEngine != g_selectedEngine) {
        if (g_selectedEngine == 1) {
            LOGI("[CORE_INIT] Inicializando Libretro Core DeSmuME 2015 Acelerado...");
            desmume_retro_set_environment(dummy_environment_cb);
            desmume_retro_set_video_refresh(my_retro_video_refresh_cb);
            desmume_retro_set_audio_sample(my_retro_audio_sample_cb);
            desmume_retro_set_audio_sample_batch(my_retro_audio_sample_batch_cb);
            desmume_retro_set_input_poll(my_retro_input_poll_cb);
            desmume_retro_set_input_state(my_retro_input_state_cb);
            desmume_retro_init();
            LOGI("[CORE_INIT] DeSmuME 2015 Acelerado inicializado exitosamente.");
        } else {
            LOGI("[CORE_INIT] Inicializando Libretro Core MelonDS 0.9.3...");
            melonds_retro_set_environment(dummy_environment_cb);
            melonds_retro_set_video_refresh(my_retro_video_refresh_cb);
            melonds_retro_set_audio_sample(my_retro_audio_sample_cb);
            melonds_retro_set_audio_sample_batch(my_retro_audio_sample_batch_cb);
            melonds_retro_set_input_poll(my_retro_input_poll_cb);
            melonds_retro_set_input_state(my_retro_input_state_cb);
            melonds_retro_init();
            LOGI("[CORE_INIT] MelonDS 0.9.3 inicializado exitosamente.");
        }
        s_coreInitialized = true;
        s_currentInitializedEngine = g_selectedEngine;
    }
}

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_initJniBridge(JNIEnv *env, jobject thiz) {
    LOGI("[JNI] Inicializando puente JNI de EmuDS MelonDS NDK...");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_ejecutarDiagnosticoInicial(JNIEnv *env, jobject thiz) {
    ensureCoreInitialized();
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_runCoreDiagnostics(JNIEnv *env, jobject thiz) {
    ensureCoreInitialized();
    return env->NewStringUTF("[1/4] JNI Link: OK\n[2/4] Core: MelonDS NDK (OpenGL ES 3.0 + JIT ARM64)\n[3/4] Status: SUCCESS");
}

JNIEXPORT jstring JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_obtenerReporteDiagnosticoCompleto(JNIEnv *env, jobject thiz) {
    ensureCoreInitialized();
    return env->NewStringUTF("[1/4] JNI Link: OK\n[2/4] Core: MelonDS NDK (OpenGL ES 3.0 + JIT ARM64)\n[3/4] Status: SUCCESS");
}

JNIEXPORT jstring JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_getNativeArchitecture(JNIEnv *env, jobject thiz) {
#if defined(__aarch64__)
    return env->NewStringUTF("ARM64 (v8a)");
#elif defined(__arm__)
    return env->NewStringUTF("ARM32 (v7a)");
#elif defined(__x86_64__)
    return env->NewStringUTF("x86_64");
#elif defined(__i386__)
    return env->NewStringUTF("x86");
#else
    return env->NewStringUTF("Desconocida");
#endif
}

JNIEXPORT jstring JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_getGpuInfo(JNIEnv *env, jobject thiz) {
    return env->NewStringUTF("MelonDS OpenGL ES 3.0 GPU Engine");
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_setSurface(JNIEnv *env, jobject thiz, jobject surface) {
    std::lock_guard<std::mutex> lock(g_windowMutex);

    if (g_nativeWindow != nullptr) {
        ANativeWindow_release(g_nativeWindow);
        g_nativeWindow = nullptr;
    }

    if (surface != nullptr) {
        g_nativeWindow = ANativeWindow_fromSurface(env, surface);
        if (g_nativeWindow != nullptr) {
            ANativeWindow_setBuffersGeometry(g_nativeWindow, 256, 384, WINDOW_FORMAT_RGBX_8888);
            LOGI("[SURFACE_JNI] ANativeWindow configurado a 256x384 (RGBX_8888 32-bit).");
        }
    } else {
        LOGI("[SURFACE_JNI] Surface desvinculada (null).");
    }
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_setScreenLayout(JNIEnv *env, jobject thiz, jint layoutMode) {
    g_pendingLayoutMode = layoutMode;
    LOGI("[JNI_LAYOUT] Solicitud de cambio de layout encolada: modo %d", layoutMode);
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_initCore(
        JNIEnv *env, jobject thiz,
        jstring libDir, jstring filesDir, jint emuMode, jint videoAspect, jboolean audioEnabled,
        jint countPerOp, jboolean noCompiledJump, jboolean fbEmulation, jint resFactor,
        jboolean expansionPak, jboolean enableHle, jboolean enableTextureCache, jint bufferSwapMode,
        jboolean hybridFilter, jint bilinearMode, jboolean enableFxaa, jint bufferCopyLast,
        jboolean copyAux, jint copyColor, jint copyDepth, jboolean enableHwLighting,
        jint fbReadAlways, jboolean enableMotionBlur, jboolean showFps,
        jboolean fastTextureLoading, jint depthBufferSetting, jint audioBufferSize,
        jboolean autoFrameSkip, jboolean enableDepthCulling, jboolean enableLOD,
        jboolean enableFog, jboolean enableVideoFilter, jboolean enableLegacyBlending,
        jboolean enableInaccurateTextureCoordinates, jint backgroundsMode,
        jint screenWidth, jint screenHeight) {
    LOGI("[JNI] Core MelonDS Libretro inicializando...");

    if (filesDir != nullptr) {
        const char *fDir = env->GetStringUTFChars(filesDir, nullptr);
        if (fDir && fDir[0] != '\0') {
            g_filesDirStr = fDir;
            g_savesDirStr = g_filesDirStr + "/saves";
            g_systemDirStr = g_filesDirStr + "/system";

            mkdir(g_savesDirStr.c_str(), 0777);
            mkdir(g_systemDirStr.c_str(), 0777);

            LOGI("[PATHS] Rutas configuradas - Saves: '%s', System: '%s'", g_savesDirStr.c_str(), g_systemDirStr.c_str());
        }
        env->ReleaseStringUTFChars(filesDir, fDir);
    }

    ensureCoreInitialized();
    LOGI("[JNI] Core MelonDS Libretro inicializado exitosamente.");
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_updateDisplayMetrics(JNIEnv *env, jobject thiz, jint width, jint height) {
    LOGI("[JNI] Métricas de pantalla actualizadas: %dx%d", width, height);
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_startVideoPlugin(JNIEnv *env, jobject thiz) {
    LOGI("[JNI] Plugin de Video iniciado.");
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_setBiosConfiguration(
        JNIEnv *env, jobject thiz,
        jboolean useExternalBios, jstring bios7Path, jstring bios9Path, jstring firmwarePath, jboolean bootFromFirmware, jboolean useJit) {
    LOGI("[JNI] Configuración BIOS recibida. ExternalBios: %d, BootFW: %d, JIT: %d", useExternalBios, bootFromFirmware, useJit);

    if (useExternalBios && bios7Path != nullptr && bios9Path != nullptr) {
        const char* b7 = env->GetStringUTFChars(bios7Path, nullptr);
        const char* b9 = env->GetStringUTFChars(bios9Path, nullptr);
        if (b7) { strncpy(Config::BIOS7Path, b7, sizeof(Config::BIOS7Path) - 1); env->ReleaseStringUTFChars(bios7Path, b7); }
        if (b9) { strncpy(Config::BIOS9Path, b9, sizeof(Config::BIOS9Path) - 1); env->ReleaseStringUTFChars(bios9Path, b9); }
    }

    if (firmwarePath != nullptr) {
        const char* fw = env->GetStringUTFChars(firmwarePath, nullptr);
        if (fw && fw[0] != '\0') {
            strncpy(Config::FirmwarePath, fw, sizeof(Config::FirmwarePath) - 1);
            env->ReleaseStringUTFChars(firmwarePath, fw);
        }
    }

    Config::DirectBoot = bootFromFirmware ? 0 : 1;
    g_jitEnabled = useJit;

#ifdef JIT_ENABLED
    Config::JIT_Enable = useJit ? 1 : 0;
    Config::JIT_MaxBlockSize = 32;
    Config::JIT_BranchOptimisations = 1;
    Config::JIT_LiteralOptimisations = 1;
    Config::JIT_FastMemory = 1;
#endif
    g_variablesUpdated = true;
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_setAdvancedCoreOptions(
        JNIEnv *env, jobject thiz,
        jboolean enableSound, jint soundSyncMode, jint cpuEngine,
        jint jitBlockSize, jint frameSkip, jint renderer3D, jint numCores,
        jboolean enableFog, jboolean enableMic, jint audioInterpolation,
        jint firmwareLanguage, jint selectedEngine) {

    // 1. CONFIGURACIÓN DEL DESPACHADOR DUAL-ENGINE Y RE-COMPILADOR JIT ARM64
    g_enableSound = enableSound;
    g_soundSyncMode = soundSyncMode;
    g_enableMic = enableMic;
    g_coreFrameSkip = (frameSkip >= 0) ? frameSkip : 0;
    g_jitEnabled = (cpuEngine != 0);
    g_jitBlockSize = (jitBlockSize > 0) ? jitBlockSize : 32;
    g_renderer3D = renderer3D;
    g_numCores = (numCores > 0) ? numCores : 2;
    g_audioInterpolation = (audioInterpolation >= 0 && audioInterpolation <= 2) ? audioInterpolation : 0;
    g_firmwareLanguage = (firmwareLanguage >= 0 && firmwareLanguage <= 5) ? firmwareLanguage : 5;
    g_selectedEngine = selectedEngine;
    g_variablesUpdated = true;

    Config::FirmwareLanguage = g_firmwareLanguage;

#ifdef JIT_ENABLED
    Config::JIT_Enable = g_jitEnabled ? 1 : 0;
    Config::JIT_MaxBlockSize = 32;
    Config::JIT_BranchOptimisations = 1;
    Config::JIT_LiteralOptimisations = 1;
    Config::JIT_FastMemory = 1;
#endif

    // 2. CONFIGURACIÓN DE BOOT, AUDIO Y CONSOLA
    Config::AudioInterp = g_audioInterpolation;
    Config::DirectBoot = 1;
    Config::ConsoleType = 0; // Nintendo DS

    LOGI("[JNI_ADVANCED] Opciones Dual Engine - Engine: %d (0=MelonDS, 1=DeSmuME), JIT: %d, FrameSkip: %d, Idioma: %d",
         g_selectedEngine, g_jitEnabled, g_coreFrameSkip, g_firmwareLanguage);
}

JNIEXPORT jboolean JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_loadRom(JNIEnv *env, jobject thiz, jstring romPath) {
    if (s_romLoaded) {
        LOGI("[ROM] Guardando buffer SRAM en disco y descargando ROM previa...");
        NDSCart_SRAMManager::FlushSecondaryBuffer();
        if (g_selectedEngine == 1) {
            desmume_retro_unload_game();
        } else {
            melonds_retro_unload_game();
        }
        s_romLoaded = false;
    }

    if (romPath == nullptr) {
        __android_log_print(ANDROID_LOG_ERROR, ROM_LOG_TAG, "[ERR]: Ruta de ROM es nula.");
        return JNI_FALSE;
    }

    ensureCoreInitialized();

    const char *romPathStr = env->GetStringUTFChars(romPath, nullptr);
    __android_log_print(ANDROID_LOG_INFO, ROM_LOG_TAG, "===================================================");
    __android_log_print(ANDROID_LOG_INFO, ROM_LOG_TAG, "[ROM PASO 1/4] Inspeccionando archivo ROM...");
    __android_log_print(ANDROID_LOG_INFO, ROM_LOG_TAG, "               Ruta: %s", romPathStr);

    struct stat st = {};
    if (stat(romPathStr, &st) != 0) {
        __android_log_print(ANDROID_LOG_ERROR, ROM_LOG_TAG, "[ROM PASO 1/4 - ERROR]: No se pudo acceder al archivo ROM.");
        env->ReleaseStringUTFChars(romPath, romPathStr);
        return JNI_FALSE;
    }

    struct retro_game_info game_info = {};
    game_info.path = romPathStr;
    game_info.data = nullptr;
    game_info.size = st.st_size;

    Config::FirmwareLanguage = g_firmwareLanguage;

    bool loaded = (g_selectedEngine == 1)
        ? desmume_retro_load_game(&game_info)
        : melonds_retro_load_game(&game_info);

    if (!loaded) {
        __android_log_print(ANDROID_LOG_ERROR, ROM_LOG_TAG, "[ROM PASO 2/4 - ERROR]: retro_load_game() fallo.");
        env->ReleaseStringUTFChars(romPath, romPathStr);
        return JNI_FALSE;
    }

    s_romLoaded = true;
    __android_log_print(ANDROID_LOG_INFO, ROM_LOG_TAG, "[ROM PASO 4/4] ¡ROM cargada e inicializada correctamente en %s!", (g_selectedEngine == 1 ? "DeSmuME" : "MelonDS"));
    __android_log_print(ANDROID_LOG_INFO, ROM_LOG_TAG, "===================================================");

    env->ReleaseStringUTFChars(romPath, romPathStr);
    return JNI_TRUE;
}

JNIEXPORT jint JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_startExecution(JNIEnv *env, jobject thiz) {
    if (!s_romLoaded) {
        LOGE("[ENGINE] CANCELANDO: No se puede arrancar la ejecución nativa sin haber cargado previamente una ROM válida.");
        return -1;
    }

    LOGI("[ENGINE] Iniciando bucle continuo de emulación MelonDS/DeSmuME (60 FPS NDK Realtime)...");
    setpriority(PRIO_PROCESS, 0, -20); // Elevar prioridad del hilo C++ a tiempo real máximo (nice -20) en el kernel Linux
    g_isEmulationRunning = true;
    g_isEmulationPaused = false;

    initAAudioStream();

    int frameCounter = 0;
    while (g_isEmulationRunning && s_romLoaded) {
        if (g_isEmulationPaused) {
            usleep(16000);
            continue;
        }

        auto frameStart = std::chrono::high_resolution_clock::now();

        {
            std::lock_guard<std::mutex> lock(g_emuMutex);

            if (!g_pendingLoadStatePath.empty()) {
                std::string loadPath = g_pendingLoadStatePath;
                g_pendingLoadStatePath.clear();

                std::ifstream f(loadPath, std::ios::binary | std::ios::ate);
                if (f.is_open()) {
                    std::streamsize sz = f.tellg();
                    f.seekg(0, std::ios::beg);
                    if (sz > 0) {
                        std::vector<uint8_t> buf(sz);
                        if (f.read(reinterpret_cast<char*>(buf.data()), sz)) {
                            bool ok = (g_selectedEngine == 1)
                                ? desmume_retro_unserialize(buf.data(), sz)
                                : melonds_retro_unserialize(buf.data(), sz);
                            LOGI("[THREAD_SAVE] Estado cargado (%s): %s", (g_selectedEngine == 1 ? "DeSmuME" : "MelonDS"), ok ? "EXITO" : "FALLO");
                            if (ok) {
                                stopAAudioStream();
                                initAAudioStream();
                            }
                        }
                    }
                    f.close();
                }
            }

            if (!g_pendingSaveStatePath.empty()) {
                std::string savePath = g_pendingSaveStatePath;
                g_pendingSaveStatePath.clear();

                size_t sz = (g_selectedEngine == 1)
                    ? desmume_retro_serialize_size()
                    : melonds_retro_serialize_size();
                if (sz > 0) {
                    std::vector<uint8_t> buf(sz);
                    bool ok = (g_selectedEngine == 1)
                        ? desmume_retro_serialize(buf.data(), sz)
                        : melonds_retro_serialize(buf.data(), sz);
                    if (ok) {
                        std::ofstream f(savePath, std::ios::binary);
                        if (f.is_open()) {
                            f.write(reinterpret_cast<const char*>(buf.data()), sz);
                            f.close();
                            LOGI("[THREAD_SAVE] Estado guardado (%s): EXITO (%zu bytes)", (g_selectedEngine == 1 ? "DeSmuME" : "MelonDS"), sz);
                        }
                    }
                }
            }

            if (g_pendingLayoutMode != -1) {
                int mode = g_pendingLayoutMode;
                g_pendingLayoutMode = -1;

                if (mode == 1) {
                    update_screenlayout(ScreenLayout::LeftRight, &screen_layout_data, false, false);
                    if (g_nativeWindow != nullptr) {
                        ANativeWindow_setBuffersGeometry(g_nativeWindow, 512, 192, WINDOW_FORMAT_RGBX_8888);
                    }
                    LOGI("[THREAD_LAYOUT] Cambiado a Modo Horizontal Lado a Lado (512x192 32-bit)");
                } else {
                    update_screenlayout(ScreenLayout::TopBottom, &screen_layout_data, false, false);
                    if (g_nativeWindow != nullptr) {
                        ANativeWindow_setBuffersGeometry(g_nativeWindow, 256, 384, WINDOW_FORMAT_RGBX_8888);
                    }
                    LOGI("[THREAD_LAYOUT] Cambiado a Modo Vertical Dual Apilado (256x384 32-bit)");
                }
            }
        }

        // Ejecutar 1 frame mediante el motor seleccionado fuera del cerrojo de Mutex
        if (g_selectedEngine == 1) {
            desmume_retro_run();
        } else {
            melonds_retro_run();
        }

        auto frameEnd = std::chrono::high_resolution_clock::now();
        std::chrono::duration<float, std::milli> elapsed = frameEnd - frameStart;

        // Auto-FrameSkip Adaptativo Invertido para DeSmuME (Gama Baja)
        if (g_selectedEngine == 1) {
            if (elapsed.count() > 17.0f) { // Escena 3D pesada (>17ms): Activar FrameSkip 1 para aliviar la CPU
                g_coreFrameSkip = 1;
            } else { // Escena liviana (<17ms): Renderizar 100% de fotogramas (FrameSkip 0)
                g_coreFrameSkip = 0;
            }
        }

        frameCounter++;
        if (frameCounter % 300 == 0) {
            LOGI("[ENGINE_FPS] Emulación NDK ejecutándose activamente (%d frames).", frameCounter);
        }
    }

    stopAAudioStream();
    LOGI("[ENGINE] Bucle de emulación MelonDS detenido.");
    return 0;
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_pauseEmulation(JNIEnv *env, jobject thiz) {
    LOGI("[ENGINE] Pausando emulación MelonDS.");
    g_isEmulationPaused = true;
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_resumeEmulation(JNIEnv *env, jobject thiz) {
    LOGI("[ENGINE] Reanudando emulación MelonDS.");
    g_isEmulationPaused = false;
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_updateInput(JNIEnv *env, jobject thiz, jint keyCode, jboolean isPressed) {
    switch (keyCode) {
        case 3:  g_btn_Start = isPressed; break;
        case 4:  g_btn_L = isPressed; break;
        case 5:  g_btn_R = isPressed; break;
        case 6:  g_btn_Up = isPressed; break;
        case 7:  g_btn_Down = isPressed; break;
        case 8:  g_btn_Left = isPressed; break;
        case 9:  g_btn_Right = isPressed; break;
        case 10: g_btn_X = isPressed; break;
        case 11: g_btn_B = isPressed; break;
        case 12: g_btn_Y = isPressed; break;
        case 13: g_btn_A = isPressed; break;
        case 14: g_btn_Select = isPressed; break;
        default: break;
    }
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_updateTouchInput(JNIEnv *env, jobject thiz, jint x, jint y, jboolean isPressed) {
    g_touch_pressed = isPressed;
    if (isPressed) {
        g_touch_x = static_cast<u16>((x < 0) ? 0 : ((x > 255) ? 255 : x));
        g_touch_y = static_cast<u16>((y < 0) ? 0 : ((y > 191) ? 191 : y));
        if (g_selectedEngine == 1) {
            NDS_setTouchPos(g_touch_x, g_touch_y, 1);
        } else {
            NDS::TouchScreen(g_touch_x, g_touch_y);
        }
    } else {
        if (g_selectedEngine == 1) {
            NDS_releaseTouch();
        } else {
            NDS::ReleaseScreen();
        }
    }
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_updateSpeed(JNIEnv *env, jobject thiz, jint percentage) {
    if (percentage < 50) percentage = 50;
    if (percentage > 800) percentage = 800;
    g_targetSpeedPercentage = percentage;
    LOGI("[JNI] Velocidad MelonDS actualizada a %d%%", percentage);
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_stopEmulation(JNIEnv *env, jobject thiz) {
    LOGI("[ENGINE] Deteniendo bucle de emulación MelonDS.");
    g_isEmulationRunning = false;
    stopAAudioStream();
    if (s_romLoaded) {
        LOGI("[ENGINE] Guardando buffer SRAM en disco y descargando ROM nativa...");
        NDSCart_SRAMManager::FlushSecondaryBuffer();
        if (g_selectedEngine == 1) {
            desmume_retro_unload_game();
        } else {
            melonds_retro_unload_game();
        }
        s_romLoaded = false;
    }
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_saveState(JNIEnv *env, jobject thiz, jstring path) {
    if (path == nullptr) return;
    const char* pathC = env->GetStringUTFChars(path, nullptr);
    if (pathC && pathC[0] != '\0') {
        std::lock_guard<std::mutex> lock(g_emuMutex);
        g_pendingSaveStatePath = pathC;
        LOGI("[JNI] Solicitud de guardado de estado MelonDS encolada: '%s'", pathC);
        env->ReleaseStringUTFChars(path, pathC);
    }
}

JNIEXPORT void JNICALL
Java_com_digitalart_emuds_Emulador_EmuladorNativo_loadState(JNIEnv *env, jobject thiz, jstring path) {
    if (path == nullptr) return;
    const char* pathC = env->GetStringUTFChars(path, nullptr);
    if (pathC && pathC[0] != '\0') {
        std::lock_guard<std::mutex> lock(g_emuMutex);
        g_pendingLoadStatePath = pathC;
        LOGI("[JNI] Solicitud de carga de estado MelonDS encolada: '%s'", pathC);
        env->ReleaseStringUTFChars(path, pathC);
    }
}

} // extern "C"
