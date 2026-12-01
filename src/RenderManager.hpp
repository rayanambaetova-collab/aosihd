#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gdmod {

enum class RenderQuality {
    Low,
    Medium,
    High,
    Ultra4K
};

struct RenderPreset {
    int width = 1920;
    int height = 1080;
    int fps = 60;
    int bitrateKbps = 25000;
    const char* label = "1080p60";
};

inline RenderPreset getRenderPreset(RenderQuality quality) {
    switch (quality) {
        case RenderQuality::Low:
            return { 1280, 720, 60, 12000, "720p60" };
        case RenderQuality::Medium:
            return { 1920, 1080, 60, 25000, "1080p60" };
        case RenderQuality::High:
            return { 2560, 1440, 60, 45000, "1440p60" };
        case RenderQuality::Ultra4K:
            return { 3840, 2160, 60, 80000, "4K60" };
        default:
            return { 1920, 1080, 60, 25000, "1080p60" };
    }
}

class RenderManager {
public:
    static RenderManager& get();

    void loadSettings();
    void saveSettings() const;

    void setQuality(RenderQuality quality);
    RenderQuality getQuality() const;

    void setOutputPath(const std::filesystem::path& path);
    const std::filesystem::path& getOutputPath() const;

    bool startRender();
    bool startRender(const std::filesystem::path& outputPath);
    void captureFrame(const uint8_t* rgbaData, size_t width, size_t height);
    bool stopRender();

    bool isRendering() const;
    size_t getEncodedFrameCount() const;
    std::string getStatusText() const;

private:
    RenderManager() = default;

    void applyQualityPreset();

    RenderQuality m_quality = RenderQuality::Medium;
    RenderPreset m_preset = getRenderPreset(RenderQuality::Medium);
    std::filesystem::path m_outputPath = "rendered_run.mp4";
    bool m_rendering = false;
    size_t m_encodedFrames = 0;
    std::vector<uint8_t> m_frameBuffer{};
};

} // namespace gdmod
