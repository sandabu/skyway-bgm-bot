#include "ducker.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kProcessIntervalMs = 10.0f;
// 声が続いたときに音量を下げきるまでの時間と、声が止んでから元の音量に戻しきるまでの時間
// 戻す方を遅くすることで、単語の間のような短い途切れでは音量がほとんど戻らない。
constexpr float kFadeDownMs = 500.0f;
constexpr float kFadeUpMs   = 3000.0f;

}  // namespace

Ducker::Ducker(const Options& options) : options_(options), gain_db_(options.volume_db) {}

void Ducker::NotifyVoice() { voice_detected_ = true; }

void Ducker::Process(int16_t* samples, int count) {
    // 声を検出した10msでは音量を少し下げ、検出しなかった10msでは少し戻す。
    const auto fade_ms = voice_detected_.exchange(false) ? kFadeDownMs : -kFadeUpMs;
    gain_db_ += options_.duck_db * kProcessIntervalMs / fade_ms;
    gain_db_ = std::clamp(gain_db_, options_.volume_db + options_.duck_db, options_.volume_db);

    const auto gain = std::pow(10.0f, gain_db_ / 20.0f);
    for (int i = 0; i < count; i++) {
        samples[i] = static_cast<int16_t>(samples[i] * gain);
    }
}
