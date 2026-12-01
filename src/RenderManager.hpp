#pragma once

#include "Types.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gdmod {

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
    void captureCurrentFrameIfRendering();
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
