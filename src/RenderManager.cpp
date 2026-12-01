#include "RenderManager.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <chrono>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

using namespace geode::prelude;

namespace gdmod {

namespace {

std::string ffErrToString(int errNum) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errNum, buf, sizeof(buf));
    return std::string(buf);
}

} // namespace

RenderManager& RenderManager::get() {
    static RenderManager instance;
    return instance;
}

RenderManager::~RenderManager() {
    stopRender();
}

void RenderManager::loadSettings() {
    auto* mod = Mod::get();
    if (!mod) {
        return;
    }

    const int qInt = mod->getSavedValue<int>("render_quality", static_cast<int>(RenderQuality::Medium));
    if (qInt >= static_cast<int>(RenderQuality::Low) && qInt <= static_cast<int>(RenderQuality::Ultra4K)) {
        m_quality = static_cast<RenderQuality>(qInt);
    }

    const std::string savedPath = mod->getSavedValue<std::string>("render_output_path", "");
    if (!savedPath.empty()) {
        setOutputPath(std::filesystem::path(savedPath));
    } else {
        const std::filesystem::path saveRoot(mod->getSaveDir().native());
        setOutputPath(saveRoot / "renders" / "gd_render.mp4");
    }
}

void RenderManager::saveSettings() {
    auto* mod = Mod::get();
    if (!mod) {
        return;
    }
    mod->setSavedValue<int>("render_quality", static_cast<int>(m_quality));
    mod->setSavedValue<std::string>("render_output_path", m_outputPath.string());
}

void RenderManager::setQuality(RenderQuality quality) {
    m_quality = quality;
    saveSettings();
}

RenderQuality RenderManager::getQuality() const {
    return m_quality;
}

void RenderManager::setOutputPath(const std::filesystem::path& path) {
    if (path.empty()) {
        return;
    }

    std::filesystem::path normalized = path;
    std::error_code ec;
    if (std::filesystem::exists(normalized, ec) && std::filesystem::is_directory(normalized, ec)) {
        normalized /= "gd_render.mp4";
    }

    if (normalized.extension() != ".mp4") {
        normalized.replace_extension(".mp4");
    }

    m_outputPath = normalized;
    saveSettings();
}

std::filesystem::path RenderManager::getOutputPath() const {
    return m_outputPath;
}

void RenderManager::setStatus(const std::string& status) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_statusText = status;
}

bool RenderManager::startRender() {
    if (m_isRendering.load()) {
        return true;
    }

    if (m_outputPath.empty()) {
        loadSettings();
    }

    std::error_code ec;
    if (m_outputPath.has_parent_path()) {
        std::filesystem::create_directories(m_outputPath.parent_path(), ec);
    }

    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_frameQueue.clear();
        m_audioQueue.clear();
    }

    m_encodedFrames.store(0);
    m_stopRequested.store(false);
    m_isRendering.store(true);
    setStatus("Encoding -> " + m_outputPath.filename().string());

    if (m_encoderThread.joinable()) {
        m_encoderThread.join();
    }
    m_encoderThread = std::thread(&RenderManager::encoderWorkerLoop, this);
    return true;
}

void RenderManager::stopRender() {
    if (!m_isRendering.load() && !m_encoderThread.joinable()) {
        return;
    }

    m_stopRequested.store(true);
    m_queueCv.notify_all();

    if (m_encoderThread.joinable()) {
        m_encoderThread.join();
    }

    m_isRendering.store(false);
    setStatus("Stopped (" + std::to_string(m_encodedFrames.load()) + " frames)");
}

bool RenderManager::isRendering() const {
    return m_isRendering.load();
}

uint64_t RenderManager::getEncodedFrameCount() const {
    return m_encodedFrames.load();
}

std::string RenderManager::getStatusText() const {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    return m_statusText;
}

void RenderManager::pushFrameToQueue(CapturedVideoFrame&& frame) {
    std::unique_lock<std::mutex> lock(m_queueMutex);
    if (m_frameQueue.size() >= MAX_QUEUED_FRAMES) {
        m_frameQueue.pop_front();
    }
    m_frameQueue.push_back(std::move(frame));
    lock.unlock();
    m_queueCv.notify_one();
}

void RenderManager::pushAudioSamplesIfRendering(
    const int16_t* samples,
    size_t sampleCountPerChannel,
    int sampleRate,
    int channels
) {
    if (!m_isRendering.load() || m_stopRequested.load() || !samples || sampleCountPerChannel == 0 || channels <= 0) {
        return;
    }

    CapturedAudioSamples chunk;
    chunk.sampleRate = sampleRate > 0 ? sampleRate : 44100;
    chunk.channels = channels;
    chunk.interleavedPcm.assign(samples, samples + (sampleCountPerChannel * static_cast<size_t>(channels)));

    std::unique_lock<std::mutex> lock(m_queueMutex);
    if (m_audioQueue.size() >= MAX_QUEUED_AUDIO_CHUNKS) {
        m_audioQueue.pop_front();
    }
    m_audioQueue.push_back(std::move(chunk));
    lock.unlock();
    m_queueCv.notify_one();
}

void RenderManager::captureCurrentFrameIfRendering() {
    if (!m_isRendering.load() || m_stopRequested.load()) {
        return;
    }

    auto* director = cocos2d::CCDirector::sharedDirector();
    auto* scene = director ? director->getRunningScene() : nullptr;
    if (!director || !scene) {
        return;
    }

    const RenderPreset preset = getRenderPreset(m_quality);
    const cocos2d::CCSize winSize = director->getWinSize();
    if (winSize.width <= 1.0f || winSize.height <= 1.0f) {
        return;
    }

    auto* renderTex = cocos2d::CCRenderTexture::create(
        preset.width,
        preset.height,
        cocos2d::kCCTexture2DPixelFormat_RGBA8888
    );
    if (!renderTex) {
        return;
    }

    renderTex->beginWithClear(0.0f, 0.0f, 0.0f, 1.0f);

    const float prevScaleX = scene->getScaleX();
    const float prevScaleY = scene->getScaleY();
    const cocos2d::CCPoint prevPos = scene->getPosition();

    scene->setScaleX(static_cast<float>(preset.width) / winSize.width);
    scene->setScaleY(static_cast<float>(preset.height) / winSize.height);
    scene->setPosition(cocos2d::CCPointZero);

    scene->visit();

    scene->setScaleX(prevScaleX);
    scene->setScaleY(prevScaleY);
    scene->setPosition(prevPos);

    CapturedVideoFrame frame;
    frame.width = preset.width;
    frame.height = preset.height;
    frame.frameIndex = m_encodedFrames.load();
    frame.rgbaPixels.resize(static_cast<size_t>(preset.width) * static_cast<size_t>(preset.height) * 4u);

    glReadPixels(
        0,
        0,
        preset.width,
        preset.height,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        frame.rgbaPixels.data()
    );

    renderTex->end();

    const size_t rowBytes = static_cast<size_t>(preset.width) * 4u;
    std::vector<uint8_t> flipped(frame.rgbaPixels.size());
    for (int y = 0; y < preset.height; ++y) {
        const size_t srcOffset = static_cast<size_t>(preset.height - 1 - y) * rowBytes;
        const size_t dstOffset = static_cast<size_t>(y) * rowBytes;
        std::memcpy(flipped.data() + dstOffset, frame.rgbaPixels.data() + srcOffset, rowBytes);
    }
    frame.rgbaPixels = std::move(flipped);

    pushFrameToQueue(std::move(frame));
}

bool RenderManager::initEncoder(
    EncoderContext& enc,
    const RenderPreset& preset,
    const std::filesystem::path& outPath,
    std::string& outError
) {
    cleanupEncoder(enc);

    const std::string outStr = outPath.string();
    int ret = avformat_alloc_output_context2(&enc.fmtCtx, nullptr, "mp4", outStr.c_str());
    if (ret < 0 || !enc.fmtCtx) {
        outError = "avformat_alloc_output_context2 failed: " + ffErrToString(ret);
        return false;
    }

    enc.videoCodec = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!enc.videoCodec) {
        outError = "H.264 encoder not found";
        cleanupEncoder(enc);
        return false;
    }

    enc.videoStream = avformat_new_stream(enc.fmtCtx, nullptr);
    if (!enc.videoStream) {
        outError = "avformat_new_stream (video) failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.videoEncCtx = avcodec_alloc_context3(enc.videoCodec);
    if (!enc.videoEncCtx) {
        outError = "avcodec_alloc_context3 (video) failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.videoEncCtx->codec_id = AV_CODEC_ID_H264;
    enc.videoEncCtx->codec_type = AVMEDIA_TYPE_VIDEO;
    enc.videoEncCtx->width = preset.width;
    enc.videoEncCtx->height = preset.height;
    enc.videoEncCtx->pix_fmt = AV_PIX_FMT_YUV420P;
    enc.videoEncCtx->bit_rate = static_cast<int64_t>(preset.bitrateMbps) * 1'000'000LL;
    enc.videoEncCtx->time_base = AVRational{ 1, preset.fps };
    enc.videoEncCtx->framerate = AVRational{ preset.fps, 1 };
    enc.videoEncCtx->gop_size = preset.fps;
    enc.videoEncCtx->max_b_frames = 2;

    if (enc.fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
        enc.videoEncCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    AVDictionary* videoOpts = nullptr;
    av_dict_set(&videoOpts, "preset", "ultrafast", 0);
    av_dict_set(&videoOpts, "tune", "zerolatency", 0);

    ret = avcodec_open2(enc.videoEncCtx, enc.videoCodec, &videoOpts);
    av_dict_free(&videoOpts);
    if (ret < 0) {
        outError = "avcodec_open2 (video) failed: " + ffErrToString(ret);
        cleanupEncoder(enc);
        return false;
    }

    ret = avcodec_parameters_from_context(enc.videoStream->codecpar, enc.videoEncCtx);
    if (ret < 0) {
        outError = "avcodec_parameters_from_context (video) failed: " + ffErrToString(ret);
        cleanupEncoder(enc);
        return false;
    }
    enc.videoStream->time_base = enc.videoEncCtx->time_base;

    enc.rgbFrame = av_frame_alloc();
    enc.yuvFrame = av_frame_alloc();
    if (!enc.rgbFrame || !enc.yuvFrame) {
        outError = "av_frame_alloc failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.rgbFrame->format = AV_PIX_FMT_RGBA;
    enc.rgbFrame->width = preset.width;
    enc.rgbFrame->height = preset.height;
    if (av_frame_get_buffer(enc.rgbFrame, 32) < 0) {
        outError = "av_frame_get_buffer (rgbFrame) failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.yuvFrame->format = AV_PIX_FMT_YUV420P;
    enc.yuvFrame->width = preset.width;
    enc.yuvFrame->height = preset.height;
    if (av_frame_get_buffer(enc.yuvFrame, 32) < 0) {
        outError = "av_frame_get_buffer (yuvFrame) failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.swsCtx = sws_getContext(
        preset.width,
        preset.height,
        AV_PIX_FMT_RGBA,
        preset.width,
        preset.height,
        AV_PIX_FMT_YUV420P,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr
    );
    if (!enc.swsCtx) {
        outError = "sws_getContext failed";
        cleanupEncoder(enc);
        return false;
    }

    enc.audioCodec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (enc.audioCodec) {
        enc.audioStream = avformat_new_stream(enc.fmtCtx, nullptr);
        if (enc.audioStream) {
            enc.audioEncCtx = avcodec_alloc_context3(enc.audioCodec);
            if (enc.audioEncCtx) {
                enc.audioEncCtx->codec_id = AV_CODEC_ID_AAC;
                enc.audioEncCtx->codec_type = AVMEDIA_TYPE_AUDIO;
                enc.audioEncCtx->sample_rate = enc.audioSampleRate;
                enc.audioEncCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
                enc.audioEncCtx->bit_rate = 192'000;

                AVChannelLayout layout;
                av_channel_layout_default(&layout, enc.audioChannels);
                av_channel_layout_copy(&enc.audioEncCtx->ch_layout, &layout);
                av_channel_layout_uninit(&layout);

                enc.audioEncCtx->time_base = AVRational{ 1, enc.audioSampleRate };

                if (enc.fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
                    enc.audioEncCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
                }

                if (avcodec_open2(enc.audioEncCtx, enc.audioCodec, nullptr) == 0 &&
                    avcodec_parameters_from_context(enc.audioStream->codecpar, enc.audioEncCtx) == 0) {
                    enc.audioStream->time_base = enc.audioEncCtx->time_base;

                    const int frameSize = enc.audioEncCtx->frame_size > 0 ? enc.audioEncCtx->frame_size : 1024;
                    enc.pcmFrame = av_frame_alloc();
                    if (enc.pcmFrame) {
                        enc.pcmFrame->format = enc.audioEncCtx->sample_fmt;
                        enc.pcmFrame->nb_samples = frameSize;
                        enc.pcmFrame->sample_rate = enc.audioEncCtx->sample_rate;
                        av_channel_layout_copy(&enc.pcmFrame->ch_layout, &enc.audioEncCtx->ch_layout);
                        if (av_frame_get_buffer(enc.pcmFrame, 0) < 0) {
                            av_frame_free(&enc.pcmFrame);
                        }
                    }

                    AVChannelLayout srcLayout;
                    av_channel_layout_default(&srcLayout, enc.audioChannels);
                    SwrContext* swrTmp = nullptr;
                    if (swr_alloc_set_opts2(
                            &swrTmp,
                            &enc.audioEncCtx->ch_layout,
                            enc.audioEncCtx->sample_fmt,
                            enc.audioEncCtx->sample_rate,
                            &srcLayout,
                            AV_SAMPLE_FMT_S16,
                            enc.audioSampleRate,
                            0,
                            nullptr
                        ) == 0 && swrTmp && swr_init(swrTmp) == 0) {
                        enc.swrCtx = swrTmp;
                    } else if (swrTmp) {
                        swr_free(&swrTmp);
                    }
                    av_channel_layout_uninit(&srcLayout);
                } else {
                    avcodec_free_context(&enc.audioEncCtx);
                    enc.audioStream = nullptr;
                }
            }
        }
    }

    if (!(enc.fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        ret = avio_open(&enc.fmtCtx->pb, outStr.c_str(), AVIO_FLAG_WRITE);
        if (ret < 0) {
            outError = "avio_open failed: " + ffErrToString(ret);
            cleanupEncoder(enc);
            return false;
        }
    }

    ret = avformat_write_header(enc.fmtCtx, nullptr);
    if (ret < 0) {
        outError = "avformat_write_header failed: " + ffErrToString(ret);
        cleanupEncoder(enc);
        return false;
    }

    enc.nextVideoPts = 0;
    enc.nextAudioPts = 0;
    enc.audioFifoBuffer.clear();
    return true;
}

void RenderManager::cleanupEncoder(EncoderContext& enc) {
    if (enc.fmtCtx && enc.fmtCtx->pb) {
        av_write_trailer(enc.fmtCtx);
    }

    if (enc.swsCtx) {
        sws_freeContext(enc.swsCtx);
        enc.swsCtx = nullptr;
    }
    if (enc.swrCtx) {
        swr_free(&enc.swrCtx);
        enc.swrCtx = nullptr;
    }
    if (enc.rgbFrame) {
        av_frame_free(&enc.rgbFrame);
        enc.rgbFrame = nullptr;
    }
    if (enc.yuvFrame) {
        av_frame_free(&enc.yuvFrame);
        enc.yuvFrame = nullptr;
    }
    if (enc.pcmFrame) {
        av_frame_free(&enc.pcmFrame);
        enc.pcmFrame = nullptr;
    }
    if (enc.videoEncCtx) {
        avcodec_free_context(&enc.videoEncCtx);
        enc.videoEncCtx = nullptr;
    }
    if (enc.audioEncCtx) {
        avcodec_free_context(&enc.audioEncCtx);
        enc.audioEncCtx = nullptr;
    }
    if (enc.fmtCtx) {
        if (enc.fmtCtx->pb && !(enc.fmtCtx->oformat->flags & AVFMT_NOFILE)) {
            avio_closep(&enc.fmtCtx->pb);
        }
        avformat_free_context(enc.fmtCtx);
        enc.fmtCtx = nullptr;
    }

    enc.videoStream = nullptr;
    enc.audioStream = nullptr;
    enc.videoCodec = nullptr;
    enc.audioCodec = nullptr;
    enc.audioFifoBuffer.clear();
}

bool RenderManager::encodeVideoFrame(EncoderContext& enc, const CapturedVideoFrame& frame, bool flush) {
    if (!enc.videoEncCtx || !enc.fmtCtx || !enc.videoStream) {
        return false;
    }

    AVFrame* frameToSend = nullptr;

    if (!flush) {
        const size_t expectedBytes = static_cast<size_t>(frame.width) * static_cast<size_t>(frame.height) * 4u;
        if (frame.rgbaPixels.size() < expectedBytes ||
            frame.width != enc.videoEncCtx->width ||
            frame.height != enc.videoEncCtx->height) {
            return true;
        }

        if (av_frame_make_writable(enc.rgbFrame) < 0 || av_frame_make_writable(enc.yuvFrame) < 0) {
            return false;
        }

        const size_t srcRowBytes = static_cast<size_t>(frame.width) * 4u;
        for (int y = 0; y < frame.height; ++y) {
            std::memcpy(
                enc.rgbFrame->data[0] + static_cast<size_t>(y) * static_cast<size_t>(enc.rgbFrame->linesize[0]),
                frame.rgbaPixels.data() + static_cast<size_t>(y) * srcRowBytes,
                srcRowBytes
            );
        }

        sws_scale(
            enc.swsCtx,
            enc.rgbFrame->data,
            enc.rgbFrame->linesize,
            0,
            frame.height,
            enc.yuvFrame->data,
            enc.yuvFrame->linesize
        );

        enc.yuvFrame->pts = enc.nextVideoPts++;
        frameToSend = enc.yuvFrame;
    }

    int ret = avcodec_send_frame(enc.videoEncCtx, frameToSend);
    if (ret < 0 && ret != AVERROR_EOF) {
        log::error("RenderManager: avcodec_send_frame (video) error: {}", ffErrToString(ret));
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    if (!pkt) {
        return false;
    }

    while (true) {
        ret = avcodec_receive_packet(enc.videoEncCtx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            log::error("RenderManager: avcodec_receive_packet (video) error: {}", ffErrToString(ret));
            av_packet_free(&pkt);
            return false;
        }

        pkt->stream_index = enc.videoStream->index;
        av_packet_rescale_ts(pkt, enc.videoEncCtx->time_base, enc.videoStream->time_base);
        ret = av_interleaved_write_frame(enc.fmtCtx, pkt);
        av_packet_unref(pkt);

        if (ret < 0) {
            log::error("RenderManager: av_interleaved_write_frame (video) error: {}", ffErrToString(ret));
            av_packet_free(&pkt);
            return false;
        }
    }

    av_packet_free(&pkt);
    if (!flush) {
        m_encodedFrames.fetch_add(1);
    }
    return true;
}

bool RenderManager::encodeAudioFrame(EncoderContext& enc, AVFrame* frame) {
    if (!enc.audioEncCtx || !enc.fmtCtx || !enc.audioStream) {
        return true;
    }

    int ret = avcodec_send_frame(enc.audioEncCtx, frame);
    if (ret < 0 && ret != AVERROR_EOF) {
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    if (!pkt) {
        return false;
    }

    while (true) {
        ret = avcodec_receive_packet(enc.audioEncCtx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            av_packet_free(&pkt);
            return false;
        }

        pkt->stream_index = enc.audioStream->index;
        av_packet_rescale_ts(pkt, enc.audioEncCtx->time_base, enc.audioStream->time_base);
        av_interleaved_write_frame(enc.fmtCtx, pkt);
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    return true;
}

bool RenderManager::flushAudioFifo(EncoderContext& enc, const CapturedAudioSamples* incoming, bool flush) {
    if (!enc.audioEncCtx || !enc.swrCtx || !enc.pcmFrame) {
        return true;
    }

    if (incoming && !incoming->interleavedPcm.empty()) {
        enc.audioFifoBuffer.insert(
            enc.audioFifoBuffer.end(),
            incoming->interleavedPcm.begin(),
            incoming->interleavedPcm.end()
        );
    }

    const int channels = enc.audioChannels;
    const int defaultFrameSamples = enc.audioEncCtx->frame_size > 0 ? enc.audioEncCtx->frame_size : 1024;
    const size_t samplesPerChunk = static_cast<size_t>(defaultFrameSamples) * static_cast<size_t>(channels);

    while (enc.audioFifoBuffer.size() >= samplesPerChunk) {
        if (enc.pcmFrame->nb_samples != defaultFrameSamples) {
            av_frame_free(&enc.pcmFrame);
            enc.pcmFrame = av_frame_alloc();
            if (!enc.pcmFrame) {
                return false;
            }
            enc.pcmFrame->format = enc.audioEncCtx->sample_fmt;
            enc.pcmFrame->nb_samples = defaultFrameSamples;
            enc.pcmFrame->sample_rate = enc.audioEncCtx->sample_rate;
            av_channel_layout_copy(&enc.pcmFrame->ch_layout, &enc.audioEncCtx->ch_layout);
            if (av_frame_get_buffer(enc.pcmFrame, 0) < 0) {
                av_frame_free(&enc.pcmFrame);
                return false;
            }
        }

        if (av_frame_make_writable(enc.pcmFrame) < 0) {
            return false;
        }

        const uint8_t* srcData[1] = { reinterpret_cast<const uint8_t*>(enc.audioFifoBuffer.data()) };
        swr_convert(enc.swrCtx, enc.pcmFrame->data, defaultFrameSamples, srcData, defaultFrameSamples);

        enc.pcmFrame->pts = enc.nextAudioPts;
        enc.nextAudioPts += defaultFrameSamples;

        if (!encodeAudioFrame(enc, enc.pcmFrame)) {
            return false;
        }

        enc.audioFifoBuffer.erase(
            enc.audioFifoBuffer.begin(),
            enc.audioFifoBuffer.begin() + static_cast<std::ptrdiff_t>(samplesPerChunk)
        );
    }

    if (flush) {
        if (!enc.audioFifoBuffer.empty()) {
            const size_t remainingSamplesPerCh = enc.audioFifoBuffer.size() / static_cast<size_t>(channels);
            if (remainingSamplesPerCh > 0) {
                av_frame_free(&enc.pcmFrame);
                enc.pcmFrame = av_frame_alloc();
                if (enc.pcmFrame) {
                    enc.pcmFrame->format = enc.audioEncCtx->sample_fmt;
                    enc.pcmFrame->nb_samples = static_cast<int>(remainingSamplesPerCh);
                    enc.pcmFrame->sample_rate = enc.audioEncCtx->sample_rate;
                    av_channel_layout_copy(&enc.pcmFrame->ch_layout, &enc.audioEncCtx->ch_layout);
                    if (av_frame_get_buffer(enc.pcmFrame, 0) >= 0) {
                        const uint8_t* srcData[1] = { reinterpret_cast<const uint8_t*>(enc.audioFifoBuffer.data()) };
                        swr_convert(
                            enc.swrCtx,
                            enc.pcmFrame->data,
                            static_cast<int>(remainingSamplesPerCh),
                            srcData,
                            static_cast<int>(remainingSamplesPerCh)
                        );
                        enc.pcmFrame->pts = enc.nextAudioPts;
                        enc.nextAudioPts += static_cast<int64_t>(remainingSamplesPerCh);
                        encodeAudioFrame(enc, enc.pcmFrame);
                    }
                }
            }
            enc.audioFifoBuffer.clear();
        }
        encodeAudioFrame(enc, nullptr);
    }

    return true;
}

void RenderManager::encoderWorkerLoop() {
    const RenderPreset preset = getRenderPreset(m_quality);
    const std::filesystem::path outPath = m_outputPath;

    EncoderContext enc;
    std::string initError;
    if (!initEncoder(enc, preset, outPath, initError)) {
        log::error("RenderManager: failed to initialize FFmpeg MP4 encoder: {}", initError);
        setStatus("Error: " + initError);
        m_isRendering.store(false);
        return;
    }

    log::info(
        "RenderManager: FFmpeg MP4 encoder started -> '{}' ({}x{} @ {}fps, {}Mbps)",
        outPath.string(),
        preset.width,
        preset.height,
        preset.fps,
        preset.bitrateMbps
    );

    while (true) {
        CapturedVideoFrame videoFrame;
        bool hasVideo = false;

        CapturedAudioSamples audioChunk;
        bool hasAudio = false;

        {
            std::unique_lock<std::mutex> lock(m_queueMutex);
            m_queueCv.wait(lock, [this]() {
                return m_stopRequested.load() || !m_frameQueue.empty() || !m_audioQueue.empty();
            });

            if (!m_frameQueue.empty()) {
                videoFrame = std::move(m_frameQueue.front());
                m_frameQueue.pop_front();
                hasVideo = true;
            }

            if (!m_audioQueue.empty()) {
                audioChunk = std::move(m_audioQueue.front());
                m_audioQueue.pop_front();
                hasAudio = true;
            }

            if (!hasVideo && !hasAudio && m_stopRequested.load()) {
                break;
            }
        }

        if (hasVideo) {
            if (!encodeVideoFrame(enc, videoFrame, false)) {
                setStatus("Video encode error");
                break;
            }
        }

        if (hasAudio) {
            if (!flushAudioFifo(enc, &audioChunk, false)) {
                setStatus("Audio encode error");
                break;
            }
        }
    }

    encodeVideoFrame(enc, CapturedVideoFrame{}, true);
    flushAudioFifo(enc, nullptr, true);
    cleanupEncoder(enc);

    log::info("RenderManager: FFmpeg MP4 encoder finished, total frames: {}", m_encodedFrames.load());
}

} // namespace gdmod
