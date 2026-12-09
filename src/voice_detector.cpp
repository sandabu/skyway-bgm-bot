#include "voice_detector.hpp"

#include <array>

extern "C" {
#include <rnnoise.h>
}

namespace {

// 打鍵音のような瞬間的な音で反応しないよう、この数だけ連続して閾値を超えた場合に声とみなす。
constexpr int kMinVoicedFrames = 6;

}  // namespace

void VoiceDetector::StateDeleter::operator()(DenoiseState* state) const { rnnoise_destroy(state); }

VoiceDetector::VoiceDetector(float threshold)
    : state_(rnnoise_create(nullptr)), threshold_(threshold) {}

VoiceDetector::~VoiceDetector() = default;

bool VoiceDetector::Process(const int16_t* samples, int channels) {
    // RNNoiseはint16の値域のままのfloat・モノラルを入力とするため、全チャンネルの平均を取る。
    std::array<float, kFramesPer10Ms> mono;
    for (int i = 0; i < kFramesPer10Ms; i++) {
        float sum = 0.0f;
        for (int ch = 0; ch < channels; ch++) {
            sum += samples[i * channels + ch];
        }
        mono[i] = sum / channels;
    }

    // RNNoiseはノイズ除去後の音声も出力するが、ここでは返り値の発話確率のみを利用する。
    std::array<float, kFramesPer10Ms> denoised;
    probability_   = rnnoise_process_frame(state_.get(), denoised.data(), mono.data());
    voiced_frames_ = probability_ >= threshold_ ? voiced_frames_ + 1 : 0;
    return voiced_frames_ >= kMinVoicedFrames;
}
