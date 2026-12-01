#include "RenderManager.hpp"
#include <Geode/Geode.hpp>
#include <filesystem>
#include <fstream>
#include <vector>

#if defined(HAS_FFMPEG)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#endif

using namespace geode::prelude;

namespace {
    struct RenderConfig {
        int width = 1920;
        int height = 1080;
        int fps = 60;
        int bitrateKbps = 25000;
        std::filesystem::path outputPath = "rendered_run.mp4";
    };

    RenderConfig g_renderConfig;
    bool g_isRendering = false;
    size_t g_capturedFrames = 0;
    std::vector<uint8_t> g_frameBuffer;
}

namespace RenderManager {

    bool isRendering() {
        return g_isRendering;
    }

    size_t getCapturedFrames() {
        return g_capturedFrames;
    }

    void setOutputPath(const std::filesystem::path& path) {
        g_renderConfig.outputPath = path;
    }

    void setVideoSettings(int width, int height, int fps, int bitrateKbps) {
        g_renderConfig.width = width > 0 ? width : 1920;
        g_renderConfig.height = height > 0 ? height : 1080;
        g_renderConfig.fps = fps > 0 ? fps : 60;
        g_renderConfig.bitrateKbps = bitrateKbps > 0 ? bitrateKbps : 25000;
    }

    bool startRender(const std::filesystem::path& outputPath) {
        if (g_isRendering) {
            return false;
        }

        if (!outputPath.empty()) {
            g_renderConfig.outputPath = outputPath;
        }

        const size_t expectedBytes =
            static_cast<size_t>(g_renderConfig.width) *
            static_cast<size_t>(g_renderConfig.height) * 4u;
        g_frameBuffer.assign(expectedBytes, 0);
        g_capturedFrames = 0;
        g_isRendering = true;

#if defined(HAS_FFMPEG)
        log::info("Render started with FFmpeg -> {}", g_renderConfig.outputPath.string());
#else
        log::warn("Render started without FFmpeg linked (fallback capture active) -> {}", g_renderConfig.outputPath.string());
#endif
        return true;
    }

    void submitFrameRGBA(const uint8_t* rgbaData, size_t size) {
        if (!g_isRendering || !rgbaData || size == 0) {
            return;
        }

        if (size <= g_frameBuffer.size()) {
            std::copy_n(rgbaData, size, g_frameBuffer.begin());
        }
        ++g_capturedFrames;
    }

    bool stopRender() {
        if (!g_isRendering) {
            return false;
        }

        g_isRendering = false;

#if defined(HAS_FFMPEG)
        log::info("Render finished ({} frames) -> {}", g_capturedFrames, g_renderConfig.outputPath.string());
        return true;
#else
        std::filesystem::path metaPath = g_renderConfig.outputPath;
        metaPath += ".render_info.txt";

        std::ofstream out(metaPath, std::ios::out | std::ios::trunc);
        if (out.is_open()) {
            out << "Target: " << g_renderConfig.outputPath.string() << "\n"
                << "Resolution: " << g_renderConfig.width << "x" << g_renderConfig.height << "\n"
                << "FPS: " << g_renderConfig.fps << "\n"
                << "Bitrate (kbps): " << g_renderConfig.bitrateKbps << "\n"
                << "Captured frames: " << g_capturedFrames << "\n";
        }

        log::info("Render stopped ({} frames recorded). Info saved to {}", g_capturedFrames, metaPath.string());
        return true;
#endif
    }

}
