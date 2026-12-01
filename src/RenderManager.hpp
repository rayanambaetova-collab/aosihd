#pragma once

#include "Types.hpp"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

struct AVFormatContext;
struct AVCodecContext;
struct AVStream;
struct AVFrame;
struct SwsContext;
struct SwrContext;

namespace gdmod {

class RenderManager {
public:
    static RenderManager& get();
    ~RenderManager();

    void loadSettings();
    void saveSettings();

    void setQuality(RenderQuality quality);
    RenderQuality getQuality() const;

    void setOutputPath(const std::filesystem::path& path);
    std::filesystem::path getOutputPath() const;

    bool startRender();
    void stopRender();
    bool isRendering() const;

    uint64_t getEncodedFrameCount() const;
    std::string getStatusText() const;

    void captureCurrentFrameIfRendering();
    void pushAudioSamplesIfRendering(const int16_t* samples, size_t sampleCountPerChannel, int sampleRate, int channels);

private:
    RenderManager() = default;

    struct EncoderContext {
        AVFormatContext* fmtCtx = nullptr;

        const AVCodec* videoCodec = nullptr;
        AVCodecContext* videoEncCtx = nullptr;
        AVStream* videoStream = nullptr;
        AVFrame* rgbFrame = nullptr;
        AVFrame* yuvFrame = nullptr;
        SwsContext* swsCtx = nullptr;
        int64_t nextVideoPts = 0;

        const AVCodec* audioCodec = nullptr;
        AVCodecContext* audioEncCtx = nullptr;
        AVStream* audioStream = nullptr;
        AVFrame* pcmFrame = nullptr;
        SwrContext* swrCtx = nullptr;
        int64_t nextAudioPts = 0;
        std::vector<int16_t> audioFifoBuffer;
        int audioSampleRate = 44100;
        int audioChannels = 2;
    };

    bool initEncoder(EncoderContext& enc, const RenderPreset& preset, const std::filesystem::path& outPath, std::string& outError);
    void cleanupEncoder(EncoderContext& enc);

    bool encodeVideoFrame(EncoderContext& enc, const CapturedVideoFrame& frame, bool flush);
    bool flushAudioFifo(EncoderContext& enc, const CapturedAudioSamples* incoming, bool flush);
    bool encodeAudioFrame(EncoderContext& enc, AVFrame* frame);

    void encoderWorkerLoop();
    void pushFrameToQueue(CapturedVideoFrame&& frame);
    void setStatus(const std::string& status);

    RenderQuality m_quality = RenderQuality::Medium;
    std::filesystem::path m_outputPath;

    std::atomic<bool> m_isRendering{ false };
    std::atomic<bool> m_stopRequested{ false };
    std::atomic<uint64_t> m_encodedFrames{ 0 };

    mutable std::mutex m_stateMutex;
    std::string m_statusText = "Idle";

    mutable std::mutex m_queueMutex;
    std::condition_variable m_queueCv;
    std::deque<CapturedVideoFrame> m_frameQueue;
    std::deque<CapturedAudioSamples> m_audioQueue;
    static constexpr size_t MAX_QUEUED_FRAMES = 60;
    static constexpr size_t MAX_QUEUED_AUDIO_CHUNKS = 256;

    std::thread m_encoderThread;
};

} // namespace gdmod
