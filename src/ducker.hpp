#ifndef DUCKER_HPP_
#define DUCKER_HPP_

#include <atomic>
#include <cstdint>

// 声を検出している間だけBGMの音量を下げる(ダッキング)クラスです。
class Ducker {
public:
    struct Options {
        // 誰も話していないときのBGMの音量(dB)。0以下で指定する。
        float volume_db = -12.0f;
        // 誰かが話している間、volume_dbからさらに下げる量(dB)
        float duck_db = -18.0f;
    };

    explicit Ducker(const Options& options);

    // 声を検出したことを通知します。任意のスレッドから呼び出せます。
    void NotifyVoice();

    // 10ms分のPCMに現在の音量を適用します。必ず10msごとに1回呼び出してください。
    void Process(int16_t* samples, int count);

    // 音量を下げている最中かどうかを返します。
    bool IsDucking() const { return gain_db_ < options_.volume_db; }

    // 現在の音量(dB)を返します。
    float GainDb() const { return gain_db_; }

private:
    Options options_;
    std::atomic<bool> voice_detected_ = false;
    float gain_db_                    = 0.0f;
};

#endif  // DUCKER_HPP_
