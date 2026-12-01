#include "MacroManager.hpp"

#include "TpsManager.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>

using namespace geode::prelude;

namespace gdmod {

namespace {
constexpr char MACRO_MAGIC[8] = { 'G', 'D', 'M', 'A', 'C', 'R', 'O', '1' };
constexpr uint32_t MACRO_FORMAT_VERSION = 1;
} // namespace

MacroManager& MacroManager::get() {
    static MacroManager instance;
    return instance;
}

std::filesystem::path MacroManager::getMacrosDirectory() const {
    auto* mod = Mod::get();
    if (!mod) {
        return std::filesystem::path("macros");
    }
    // В Geode v6 getSaveDir() возвращает asp::fs::path; конвертируем через native() в std::filesystem::path
    const std::filesystem::path saveRoot(mod->getSaveDir().native());
    const std::filesystem::path dir = saveRoot / "macros";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::vector<std::string> MacroManager::listMacroFiles() const {
    std::vector<std::string> files;
    const auto dir = getMacrosDirectory();

    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return files;
    }

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        if (entry.is_regular_file(ec) && entry.path().extension() == ".gdm") {
            files.push_back(entry.path().filename().string());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

void MacroManager::setSelectedMacroFile(const std::string& fileName) {
    m_selectedFileName = fileName;
}

std::string MacroManager::getSelectedMacroFile() const {
    return m_selectedFileName;
}

std::string MacroManager::buildUniqueMacroFileName(PlayLayer* playLayer) const {
    std::string levelPart = "level";
    int idPart = 0;

    if (playLayer && playLayer->m_level) {
        idPart = playLayer->m_level->m_levelID.value();
        const std::string rawName = playLayer->m_level->m_levelName;
        levelPart.clear();
        for (unsigned char ch : rawName) {
            if (std::isalnum(ch) || ch == '_' || ch == '-') {
                levelPart.push_back(static_cast<char>(ch));
            } else if (ch == ' ') {
                levelPart.push_back('_');
            }
        }
        if (levelPart.empty()) {
            levelPart = "level";
        }
        if (levelPart.size() > 24) {
            levelPart.resize(24);
        }
    }

    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    return levelPart + "_" + std::to_string(idPart) + "_" + std::to_string(nowMs) + ".gdm";
}

void MacroManager::startRecording() {
    stop();

    m_activeMacro = MacroFileData{};
    m_activeMacro.targetTps = TpsManager::get().getTargetTps();

    auto* playLayer = PlayLayer::get();
    if (playLayer && playLayer->m_level) {
        m_activeMacro.levelName = playLayer->m_level->m_levelName;
        m_activeMacro.levelId = playLayer->m_level->m_levelID.value();
    }

    const std::string fileName = buildUniqueMacroFileName(playLayer);
    m_currentRecordPath = getMacrosDirectory() / fileName;
    m_selectedFileName = fileName;
    m_attemptStartTick = TpsManager::get().getCurrentTick();
    m_state = MacroState::Recording;
}

void MacroManager::startPlaying() {
    if (m_selectedFileName.empty()) {
        const auto files = listMacroFiles();
        if (files.empty()) {
            log::warn("MacroManager: no macro files found to play");
            return;
        }
        m_selectedFileName = files.back();
    }

    const auto filePath = getMacrosDirectory() / m_selectedFileName;
    MacroFileData loaded;
    std::string error;
    if (!loadMacroFromFile(filePath, loaded, error)) {
        log::error("MacroManager: failed to load macro '{}': {}", m_selectedFileName, error);
        return;
    }

    m_activeMacro = std::move(loaded);
    m_playbackCursor = 0;
    m_attemptStartTick = TpsManager::get().getCurrentTick();
    m_state = MacroState::Playing;
}

void MacroManager::stop() {
    if (m_state == MacroState::Recording && !m_activeMacro.frames.empty() && !m_currentRecordPath.empty()) {
        std::string error;
        if (!saveMacroToFile(m_activeMacro, m_currentRecordPath, error)) {
            log::error("MacroManager: failed to save recorded macro: {}", error);
        } else {
            log::info("MacroManager: saved {} frames to {}", m_activeMacro.frames.size(), m_currentRecordPath.string());
        }
    }

    m_state = MacroState::Idle;
    m_playbackCursor = 0;
}

MacroState MacroManager::getState() const {
    return m_state;
}

size_t MacroManager::getRecordedFrameCount() const {
    return m_activeMacro.frames.size();
}

void MacroManager::onAttemptReset(PlayLayer* playLayer) {
    m_attemptStartTick = TpsManager::get().getCurrentTick();
    m_playbackCursor = 0;

    if (m_state == MacroState::Recording && !m_activeMacro.frames.empty()) {
        std::string error;
        saveMacroToFile(m_activeMacro, m_currentRecordPath, error);

        m_activeMacro.frames.clear();
        m_activeMacro.targetTps = TpsManager::get().getTargetTps();
        const std::string nextFile = buildUniqueMacroFileName(playLayer);
        m_currentRecordPath = getMacrosDirectory() / nextFile;
        m_selectedFileName = nextFile;
    }
}

void MacroManager::onSimulationTick(GJBaseGameLayer* gameLayer, uint64_t tick) {
    if (!gameLayer) {
        return;
    }

    auto* player1 = gameLayer->m_player1;
    if (!player1 || tick < m_attemptStartTick) {
        return;
    }

    const uint64_t relativeTick = tick - m_attemptStartTick;

    if (m_state == MacroState::Recording) {
        const cocos2d::CCPoint pos = player1->getPosition();
        MacroFrame frame;
        frame.tick = relativeTick;
        frame.x = static_cast<double>(pos.x);
        frame.y = static_cast<double>(pos.y);
        frame.holdingP1 = player1->m_isHolding;
        frame.holdingP2 = gameLayer->m_player2 ? gameLayer->m_player2->m_isHolding : false;
        m_activeMacro.frames.push_back(frame);
    } else if (m_state == MacroState::Playing) {
        if (m_activeMacro.frames.empty() || m_playbackCursor >= m_activeMacro.frames.size()) {
            return;
        }

        while (m_playbackCursor + 1 < m_activeMacro.frames.size() &&
               m_activeMacro.frames[m_playbackCursor + 1].tick <= relativeTick) {
            m_playbackCursor += 1;
        }

        const MacroFrame& frame = m_activeMacro.frames[m_playbackCursor];
        if (frame.tick <= relativeTick) {
            player1->setPosition(cocos2d::CCPoint(
                static_cast<float>(frame.x),
                static_cast<float>(frame.y)
            ));
        }
    }
}

bool MacroManager::saveMacroToFile(
    const MacroFileData& data,
    const std::filesystem::path& filePath,
    std::string& outError
) const {
    if (data.frames.empty()) {
        outError = "Macro has 0 frames";
        return false;
    }

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        outError = "Cannot open file for writing";
        return false;
    }

    out.write(MACRO_MAGIC, sizeof(MACRO_MAGIC));
    out.write(reinterpret_cast<const char*>(&MACRO_FORMAT_VERSION), sizeof(MACRO_FORMAT_VERSION));

    const uint32_t nameLen = static_cast<uint32_t>(std::min<size_t>(data.levelName.size(), 256));
    out.write(reinterpret_cast<const char*>(&nameLen), sizeof(nameLen));
    out.write(data.levelName.data(), nameLen);

    out.write(reinterpret_cast<const char*>(&data.levelId), sizeof(data.levelId));
    out.write(reinterpret_cast<const char*>(&data.targetTps), sizeof(data.targetTps));

    const uint64_t frameCount = static_cast<uint64_t>(data.frames.size());
    out.write(reinterpret_cast<const char*>(&frameCount), sizeof(frameCount));

    uint64_t checksum = frameCount ^ static_cast<uint64_t>(data.levelId);
    for (const auto& f : data.frames) {
        out.write(reinterpret_cast<const char*>(&f.tick), sizeof(f.tick));
        out.write(reinterpret_cast<const char*>(&f.x), sizeof(f.x));
        out.write(reinterpret_cast<const char*>(&f.y), sizeof(f.y));
        const uint8_t flags = (f.holdingP1 ? 1u : 0u) | (f.holdingP2 ? 2u : 0u);
        out.write(reinterpret_cast<const char*>(&flags), sizeof(flags));

        uint64_t xBits = 0;
        uint64_t yBits = 0;
        std::memcpy(&xBits, &f.x, sizeof(xBits));
        std::memcpy(&yBits, &f.y, sizeof(yBits));
        checksum ^= (f.tick * 1315423911ULL) ^ xBits ^ (yBits << 1);
    }

    out.write(reinterpret_cast<const char*>(&checksum), sizeof(checksum));

    if (!out.good()) {
        outError = "Write error occurred";
        return false;
    }

    return true;
}

bool MacroManager::loadMacroFromFile(
    const std::filesystem::path& filePath,
    MacroFileData& outData,
    std::string& outError
) const {
    std::error_code ec;
    if (!std::filesystem::exists(filePath, ec) || !std::filesystem::is_regular_file(filePath, ec)) {
        outError = "File does not exist";
        return false;
    }

    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) {
        outError = "Cannot open file for reading";
        return false;
    }

    char magic[8] = {};
    in.read(magic, sizeof(magic));
    if (std::memcmp(magic, MACRO_MAGIC, sizeof(MACRO_MAGIC)) != 0) {
        outError = "Invalid file header magic";
        return false;
    }

    uint32_t version = 0;
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version != MACRO_FORMAT_VERSION) {
        outError = "Unsupported macro format version";
        return false;
    }

    MacroFileData result;
    uint32_t nameLen = 0;
    in.read(reinterpret_cast<char*>(&nameLen), sizeof(nameLen));
    if (nameLen > 256 || !in.good()) {
        outError = "Corrupted level name length";
        return false;
    }
    result.levelName.resize(nameLen);
    if (nameLen > 0) {
        in.read(result.levelName.data(), nameLen);
    }

    in.read(reinterpret_cast<char*>(&result.levelId), sizeof(result.levelId));
    in.read(reinterpret_cast<char*>(&result.targetTps), sizeof(result.targetTps));

    uint64_t frameCount = 0;
    in.read(reinterpret_cast<char*>(&frameCount), sizeof(frameCount));
    if (!in.good() || frameCount == 0 || frameCount > 10'000'000ULL) {
        outError = "Invalid frame count";
        return false;
    }

    result.frames.reserve(static_cast<size_t>(frameCount));
    uint64_t computedChecksum = frameCount ^ static_cast<uint64_t>(result.levelId);

    for (uint64_t i = 0; i < frameCount; ++i) {
        MacroFrame f;
        uint8_t flags = 0;
        in.read(reinterpret_cast<char*>(&f.tick), sizeof(f.tick));
        in.read(reinterpret_cast<char*>(&f.x), sizeof(f.x));
        in.read(reinterpret_cast<char*>(&f.y), sizeof(f.y));
        in.read(reinterpret_cast<char*>(&flags), sizeof(flags));

        if (!in.good() || !std::isfinite(f.x) || !std::isfinite(f.y)) {
            outError = "Corrupted frame data";
            return false;
        }

        f.holdingP1 = (flags & 1u) != 0;
        f.holdingP2 = (flags & 2u) != 0;

        uint64_t xBits = 0;
        uint64_t yBits = 0;
        std::memcpy(&xBits, &f.x, sizeof(xBits));
        std::memcpy(&yBits, &f.y, sizeof(yBits));
        computedChecksum ^= (f.tick * 1315423911ULL) ^ xBits ^ (yBits << 1);

        result.frames.push_back(f);
    }

    uint64_t storedChecksum = 0;
    in.read(reinterpret_cast<char*>(&storedChecksum), sizeof(storedChecksum));
    if (!in.good() || storedChecksum != computedChecksum) {
        outError = "Checksum mismatch (file corrupted)";
        return false;
    }

    outData = std::move(result);
    return true;
}

} // namespace gdmod
