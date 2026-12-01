#pragma once

#include <cstdint>

namespace gdmod {

class TpsManager {
public:
    static TpsManager& get();

    void loadSettings();
    void saveSettings();

    void setTargetTps(double tps);
    double getTargetTps() const;

    void setTpsBypassEnabled(bool enabled);
    bool isTpsBypassEnabled() const;

    void setFrameStepperEnabled(bool enabled);
    bool isFrameStepperEnabled() const;

    bool requestStepOneFrame();
    double getStepDeltaSeconds() const;

    uint32_t consumeSimulationSteps(float rawDt, double& outStepDt);

    uint64_t getCurrentTick() const;
    double getSimulatedTimeSeconds() const;
    void resetCounters();

private:
    TpsManager() = default;

    double m_targetTps = 240.0;
    bool m_tpsBypassEnabled = true;

    bool m_frameStepperEnabled = false;
    bool m_pendingSingleStep = false;
    bool m_stepLockActive = false;

    double m_accumulator = 0.0;
    uint64_t m_currentTick = 0;
    double m_simulatedTime = 0.0;
};

} // namespace gdmod
