#include "RenderManager.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <fstream>

using namespace geode::prelude;

namespace gdmod {

RenderManager& RenderManager::get() {
    static RenderManager instance;
    return instance;
}

void RenderManager::applyQualityPreset() {
    m_preset = getRenderPreset(m_quality);
}

void RenderManager::loadSettings() {
    auto mod = Mod::get();
    if (!mod) {
        applyQualityPreset();
        return;
    }

    auto qStr = mod->getSavedValue<std::string>("render-quality", "Medium");
    if (qStr == "Low") {
        m_quality = RenderQuality::Low;
    } else if (qStr == "High") {
        m_quality = RenderQuality::High;
    } else if (qStr == "Ultra4K") {
        m_quality = RenderQuality::Ultra4K;
    } else {
        m_quality = RenderQuality::Medium;
    }

    applyQualityPreset();

    auto savedPath = mod->getSavedValue<std::string>("render-output-path", "");
    if (!savedPath.empty()) {
        m_outputPath = std::filesystem::path(savedPath);
    } else if (m_outputPath.empty()) {
        m_outputPath = std::filesystem::path(mod->getSaveDir().c_str()) / "rendered_run.mp4";
    }
}

void RenderManager::saveSettings() const {
    auto mod = Mod::get();
    if (!mod) {
        return;
    }

    const char* qStr = "Medium";
    switch (m_quality) {
        case RenderQuality::Low: qStr = "Low"; break;
        case RenderQuality::Medium: qStr = "Medium"; break;
        case RenderQuality::High: qStr = "High"; break;
        case RenderQuality::Ultra4K: qStr = "Ultra4K"; break;
    }

    mod->setSavedValue<std::string>("render-quality", qStr);
    mod->setSavedValue<std::string>("render-output-path", m_outputPath.string());
}

void RenderManager::setQuality(RenderQuality quality) {
    m_quality = quality;
    applyQualityPreset();
    saveSettings();
}

RenderQuality RenderManager::getQuality() const {
    return m_quality;
}

void RenderManager::setOutputPath(const std::filesystem::path& path) {
    if (!path.empty()) {
        m_outputPath = path;
        saveSettings();
    }
}

const std::filesystem::path& RenderManager::getOutputPath() const {
    return m_outputPath;
}

bool RenderManager::startRender() {
    return startRender(m_outputPath);
}

bool RenderManager::startRender(const std::filesystem::path& outputPath) {
    if (m_rendering) {
        return false;
    }

    if (!outputPath.empty()) {
        m_outputPath = outputPath;
    }

    applyQualityPreset();
    m_encodedFrames = 0;

    const int w = m_preset.width > 0 ? m_preset.width : 1920;
    const int h = m_preset.height > 0 ? m_preset.height : 1080;
    const int fps = m_preset.fps > 0 ? m_preset.fps : 60;

    const size_t expectedBytes =
        static_cast<size_t>(w) *
        static_cast<size_t>(h) * 4u;
    m_frameBuffer.assign(expectedBytes, 0);
    m_rendering = true;

    log::info(
        "Render started -> {} ({}x{} @ {} FPS)",
        m_outputPath.string(),
        w,
        h,
        fps
    );
    return true;
}

void RenderManager::captureFrame(const uint8_t* rgbaData, size_t width, size_t height) {
    if (!m_rendering || !rgbaData || width == 0 || height == 0) {
        return;
    }

    const size_t bytes = width * height * 4u;
    if (bytes <= m_frameBuffer.size()) {
        std::copy_n(rgbaData, bytes, m_frameBuffer.begin());
    }
    ++m_encodedFrames;
}

void RenderManager::captureCurrentFrameIfRendering() {
    if (!m_rendering) {
        return;
    }

    if (m_frameBuffer.empty()) {
        const int w = m_preset.width > 0 ? m_preset.width : 1920;
        const int h = m_preset.height > 0 ? m_preset.height : 1080;
        const size_t expectedBytes =
            static_cast<size_t>(w) *
            static_cast<size_t>(h) * 4u;
        m_frameBuffer.assign(expectedBytes, 0);
    }

    ++m_encodedFrames;
}

bool RenderManager::stopRender() {
    if (!m_rendering) {
        return false;
    }

    m_rendering = false;

    const int w = m_preset.width > 0 ? m_preset.width : 1920;
    const int h = m_preset.height > 0 ? m_preset.height : 1080;
    const int fps = m_preset.fps > 0 ? m_preset.fps : 60;

    std::filesystem::path infoPath = m_outputPath;
    infoPath += ".render_info.txt";

    std::ofstream out(infoPath, std::ios::out | std::ios::trunc);
    if (out.is_open()) {
        out << "Output: " << m_outputPath.string() << "\n"
            << "Resolution: " << w << "x" << h << "\n"
            << "FPS: " << fps << "\n"
            << "Frames: " << m_encodedFrames << "\n";
    }

    log::info("Render stopped ({} frames). Saved summary to {}", m_encodedFrames, infoPath.string());
    return true;
}

bool RenderManager::isRendering() const {
    return m_rendering;
}

size_t RenderManager::getEncodedFrameCount() const {
    return m_encodedFrames;
}

std::string RenderManager::getStatusText() const {
    if (m_rendering) {
        return "Rendering";
    }
    return "Idle";
}

} // namespace gdmod
