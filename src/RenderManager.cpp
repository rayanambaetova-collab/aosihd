#include "RenderManager.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <fstream>

using namespace geode::prelude;

RenderManager& RenderManager::get() {
    static RenderManager instance;
    return instance;
}

void RenderManager::setSettings(const RenderSettings& settings) {
    m_settings = settings;
    if (m_settings.width <= 0) m_settings.width = 1920;
    if (m_settings.height <= 0) m_settings.height = 1080;
    if (m_settings.fps <= 0) m_settings.fps = 60;
    if (m_settings.bitrateKbps <= 0) m_settings.bitrateKbps = 25000;
}

const RenderSettings& RenderManager::getSettings() const {
    return m_settings;
}

void RenderManager::setOutputPath(const std::filesystem::path& path) {
    if (!path.empty()) {
        m_settings.outputPath = path;
    }
}

void RenderManager::setResolution(int width, int height) {
    if (width > 0) m_settings.width = width;
    if (height > 0) m_settings.height = height;
}

void RenderManager::setFps(int fps) {
    if (fps > 0) m_settings.fps = fps;
}

void RenderManager::setBitrateKbps(int bitrateKbps) {
    if (bitrateKbps > 0) m_settings.bitrateKbps = bitrateKbps;
}

bool RenderManager::startRender(const std::filesystem::path& outputPath) {
    if (m_rendering) {
        return false;
    }

    if (!outputPath.empty()) {
        m_settings.outputPath = outputPath;
    }

    m_frameCount = 0;
    const size_t expectedSize = static_cast<size_t>(m_settings.width) *
                               static_cast<size_t>(m_settings.height) * 4u;
    m_lastFrame.assign(expectedSize, 0);
    m_rendering = true;

    log::info(
        "Render started -> {} ({}x{} @ {} FPS, {} kbps)",
        m_settings.outputPath.string(),
        m_settings.width,
        m_settings.height,
        m_settings.fps,
        m_settings.bitrateKbps
    );
    return true;
}

void RenderManager::captureFrame(const uint8_t* rgbaData, size_t width, size_t height) {
    if (!m_rendering || !rgbaData || width == 0 || height == 0) {
        return;
    }

    const size_t byteCount = width * height * 4u;
    if (byteCount <= m_lastFrame.size()) {
        std::copy_n(rgbaData, byteCount, m_lastFrame.begin());
    }
    ++m_frameCount;
}

bool RenderManager::stopRender() {
    if (!m_rendering) {
        return false;
    }

    m_rendering = false;

    std::filesystem::path sessionLog = m_settings.outputPath;
    sessionLog += ".render_session.txt";

    std::ofstream out(sessionLog, std::ios::out | std::ios::trunc);
    if (out.is_open()) {
        out << "Output: " << m_settings.outputPath.string() << "\n"
            << "Resolution: " << m_settings.width << "x" << m_settings.height << "\n"
            << "FPS: " << m_settings.fps << "\n"
            << "Bitrate (kbps): " << m_settings.bitrateKbps << "\n"
            << "Frames captured: " << m_frameCount << "\n";
    }

    log::info(
        "Render stopped ({} frames captured). Session info saved to {}",
        m_frameCount,
        sessionLog.string()
    );
    return true;
}

bool RenderManager::isRendering() const {
    return m_rendering;
}

size_t RenderManager::getFrameCount() const {
    return m_frameCount;
}
