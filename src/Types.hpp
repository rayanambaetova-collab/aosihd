#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gdmod {

enum class RenderQuality {
    Low = 0,     // 1280x720, 60 FPS, 8 Mbps
    Medium = 1,  // 1920x1080, 60 FPS, 16 Mbps
    High = 2,    // 2560x1440, 120 FPS, 30 Mbps
    Ultra4K = 3  // 3840x2160, 120 FPS, 60 Mbps
};

struct RenderPreset {
    const char* name;
    int width;
    int height;
    int fps;
    int bitrateMbps;
};

inline RenderPreset getRenderPreset(RenderQuality quality) {
    switch (quality) {
        case RenderQuality::Low:
            return { "Low", 1280, 720, 60, 8 };
        case RenderQuality::Medium:
            return { "Medium", 1920, 1080, 60, 16 };
        case RenderQuality::High:
            return { "High", 2560, 1440, 120, 30 };
        case RenderQuality::Ultra4K:
            return { "4K", 3840, 2160, 120, 60 };
    }
    return { "Medium", 1920, 1080, 60, 16 };
}

enum class MacroState {
    Idle,
    Recording,
    Playing
};

struct MacroFrame {
    uint64_t tick = 0;
    double x = 0.0;
    double y = 0.0;
    bool holdingP1 = false;
    bool holdingP2 = false;
};

struct MacroFileData {
    std::string levelName;
    int32_t levelId = 0;
    double targetTps = 240.0;
    std::vector<MacroFrame> frames;
};

struct CapturedVideoFrame {
    uint64_t frameIndex = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgbaPixels;
};

struct CapturedAudioSamples {
    int sampleRate = 44100;
    int channels = 2;
    std::vector<int16_t> interleavedPcm;
};

} // namespace gdmod
