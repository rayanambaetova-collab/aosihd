#include "TpsManager.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace gdmod {

namespace {
constexpr double MIN_TPS = 1.0;
constexpr double MAX_TPS = 2000.0;
constexpr double MAX_FRAME_DELTA = 0.25;
constexpr uint32_t MAX_STEPS_PER_FRAME = 16;
} // namespace

TpsManager& TpsManager::get() {
    static TpsManager instance;
    return instance;
}

void TpsManager::loadSettings() {
    auto* mod = Mod::get();
    if (!mod) {
        return;
    }

    const double savedTps = mod->getSavedValue<double>("tps_target", 240.0);
    const bool savedBypass = mod->getSavedValue<bool>("tps_bypass_enabled", true);

    m_targetTps = (std::isfinite(savedTps) && savedTps >= MIN_TPS && savedTps <= MAX_TPS)
        ? savedTps
        : 240.0;
    m_tpsBypassEnabled = savedBypass;
}

void TpsManager::saveSettings() {
    auto* mod = Mod::get();
    if (!mod) {
        return;
    }
    mod->setSavedValue<double>("tps_target", m_targetTps);
    mod->setSavedValue<bool>("tps_bypass_enabled", m_tpsBypassEnabled);
}

void TpsManager::setTargetTps(double tps) {
    if (!std::isfinite(tps)) {
        return;
    }
    m_targetTps = std::clamp(tps, MIN_TPS, MAX_TPS);
    saveSettings();
}

double TpsManager::getTargetTps() const {
    return m_targetTps;
}

void TpsManager::setTpsBypassEnabled(bool enabled) {
    m_tpsBypassEnabled = enabled;
    m_accumulator = 0.0;
    saveSettings();
}

bool TpsManager::isTpsBypassEnabled() const {
    return m_tpsBypassEnabled;
}

void TpsManager::setFrameStepperEnabled(bool enabled) {
    m_frameStepperEnabled = enabled;
    m_pendingSingleStep = false;
    m_stepLockActive = false;
    m_accumulator = 0.0;
}

bool TpsManager::isFrameStepperEnabled() const {
    return m_frameStepperEnabled;
}

bool TpsManager::requestStepOneFrame() {
    if (!m_frameStepperEnabled || m_stepLockActive || m_pendingSingleStep) {
        return false;
    }
    m_pendingSingleStep = true;
    m_stepLockActive = true;
    return true;
}

double TpsManager::getStepDeltaSeconds() const {
    const double activeTps = m_tpsBypassEnabled ? m_targetTps : 60.0;
    return 1.0 / std::max(MIN_TPS, activeTps);
}

uint32_t TpsManager::consumeSimulationSteps(float rawDt, double& outStepDt) {
    const double stepDt = getStepDeltaSeconds();
    outStepDt = stepDt;

    if (m_frameStepperEnabled) {
        if (m_pendingSingleStep) {
            m_pendingSingleStep = false;
            m_stepLockActive = false;
            m_currentTick += 1;
            m_simulatedTime += stepDt;
            return 1;
        }
        return 0;
    }

    if (rawDt <= 0.0f || !std::isfinite(rawDt)) {
        return 0;
    }

    const double clampedDt = std::min<double>(rawDt, MAX_FRAME_DELTA);

    if (!m_tpsBypassEnabled) {
        m_currentTick += 1;
        m_simulatedTime += clampedDt;
        outStepDt = clampedDt;
        return 1;
    }

    m_accumulator += clampedDt;

    uint32_t steps = 0;
    while (m_accumulator >= stepDt && steps < MAX_STEPS_PER_FRAME) {
        m_accumulator -= stepDt;
        m_currentTick += 1;
        m_simulatedTime += stepDt;
        steps += 1;
    }

    if (steps == MAX_STEPS_PER_FRAME && m_accumulator >= stepDt) {
        m_accumulator = 0.0;
    }

    return steps;
}

uint64_t TpsManager::getCurrentTick() const {
    return m_currentTick;
}

double TpsManager::getSimulatedTimeSeconds() const {
    return m_simulatedTime;
}

void TpsManager::resetCounters() {
    m_accumulator = 0.0;
    m_pendingSingleStep = false;
    m_stepLockActive = false;
    m_currentTick = 0;
    m_simulatedTime = 0.0;
}

} // namespace gdmod
