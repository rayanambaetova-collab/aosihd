#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct RenderSettings {
    int width = 1920;
    int height = 1080;
    int fps = 60;
    int bitrateKbps = 25000;
    std::filesystem::path outputPath = "rendered_run.mp4";
};

class RenderManager {
public:
    static RenderManager& get();

    void setSettings(const RenderSettings& settings);
    const RenderSettings& getSettings() const;

    void setOutputPath(const std::filesystem::path& path);
    void setResolution(int width, int height);
    void setFps(int fps);
    void setBitrateKbps(int bitrateKbps);

    bool startRender(const std::filesystem::path& outputPath = {});
    void captureFrame(const uint8_t* rgbaData, size_t width, size_t height);
    bool stopRender();

    bool isRendering() const;
    size_t getFrameCount() const;

private:
    RenderManager() = default;

    RenderSettings m_settings{};
    bool m_rendering = false;
    size_t m_frameCount = 0;
    std::vector<uint8_t> m_lastFrame{};
};
