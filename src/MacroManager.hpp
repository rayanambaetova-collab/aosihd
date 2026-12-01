#pragma once

#include "Types.hpp"
#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <vector>

namespace gdmod {

class MacroManager {
public:
    static MacroManager& get();

    std::filesystem::path getMacrosDirectory() const;
    std::vector<std::string> listMacroFiles() const;

    void setSelectedMacroFile(const std::string& fileName);
    std::string getSelectedMacroFile() const;

    void startRecording();
    void startPlaying();
    void stop();

    MacroState getState() const;
    size_t getRecordedFrameCount() const;

    void onAttemptReset(PlayLayer* playLayer);
    void onSimulationTick(GJBaseGameLayer* gameLayer, uint64_t tick);

    bool saveMacroToFile(const MacroFileData& data, const std::filesystem::path& filePath, std::string& outError) const;
    bool loadMacroFromFile(const std::filesystem::path& filePath, MacroFileData& outData, std::string& outError) const;

private:
    MacroManager() = default;

    std::string buildUniqueMacroFileName(PlayLayer* playLayer) const;

    MacroState m_state = MacroState::Idle;
    std::string m_selectedFileName;
    std::filesystem::path m_currentRecordPath;

    MacroFileData m_activeMacro;
    uint64_t m_attemptStartTick = 0;
    size_t m_playbackCursor = 0;
};

} // namespace gdmod
