#ifndef VOICE_DETECTOR_HPP_
#define VOICE_DETECTOR_HPP_

#include <cstdint>
#include <memory>

struct DenoiseState;

// RNNoise(GRUベースのニューラルネットワーク)を用いて、PCM音声に人の声が含まれるかを判定するクラスです。
// RNNoiseは内部状態を持つため、音声トラックごとにインスタンスを用意してください。
class VoiceDetector {
public:
    // RNNoiseが要求するフォーマット(48kHz・10ms)
    static constexpr int kSampleRate    = 48000;
    static constexpr int kFramesPer10Ms = kSampleRate / 100;

    // thresholdは声とみなす発話確率(0〜1)の下限です。
    explicit VoiceDetector(float threshold);
    ~VoiceDetector();

    // 48kHz・16bitの10ms分のPCMを渡し、声が含まれると判定した場合にtrueを返します。
    bool Process(const int16_t* samples, int channels);

    // 直近のフレームの発話確率(0〜1)を返します。
    float Probability() const { return probability_; }

private:
    struct StateDeleter {
        void operator()(DenoiseState* state) const;
    };

    std::unique_ptr<DenoiseState, StateDeleter> state_;
    float threshold_   = 0.0f;
    float probability_ = 0.0f;
    int voiced_frames_ = 0;
};

#endif  // VOICE_DETECTOR_HPP_
