// SkyWayに接続せず、PCM同士でダッキングの挙動を確認するためのツールです。
// 入力はどちらも48kHz・ステレオ・16bitの生のPCMで、話し声のPCMを「受信した音声」とみなしてVADにかけ、ダッキングしたBGMとミックスしてWAVに書き出します。
// ダッキングしたBGMだけのWAVも書き出せます。
// 標準出力には10msごとの発話確率・BGMのゲイン・ダッキング中かどうかをCSVで出力します。

#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>

#include "bgm_source.hpp"
#include "ducker.hpp"
#include "voice_detector.hpp"

namespace {

void WriteWav(const std::string& path, const std::vector<int16_t>& samples) {
    const uint32_t data_size   = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    const uint16_t channels    = BgmSource::kChannels;
    const uint32_t sample_rate = BgmSource::kSampleRate;
    const uint16_t block_align = channels * sizeof(int16_t);
    const uint32_t byte_rate   = sample_rate * block_align;
    const uint32_t riff_size   = 36 + data_size;
    const uint32_t fmt_size    = 16;
    const uint16_t pcm_format  = 1;
    const uint16_t bits        = 16;

    std::ofstream out(path, std::ios::binary);
    auto write = [&out](const void* data, size_t size) {
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    };
    write("RIFF", 4);
    write(&riff_size, 4);
    write("WAVEfmt ", 8);
    write(&fmt_size, 4);
    write(&pcm_format, 2);
    write(&channels, 2);
    write(&sample_rate, 4);
    write(&byte_rate, 4);
    write(&block_align, 2);
    write(&bits, 2);
    write("data", 4);
    write(&data_size, 4);
    write(samples.data(), data_size);
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 4 && argc != 5) {
        std::cerr << "ducking_sim <bgm_pcm_path> <voice_pcm_path> <mixed.wav> [bgm.wav]" << std::endl;
        return -1;
    }

    BgmSource bgm;
    BgmSource voice;
    if (!bgm.Open(argv[1]) || !voice.Open(argv[2])) {
        return -1;
    }
    VoiceDetector detector(0.5f);
    Ducker ducker(Ducker::Options{});

    std::array<int16_t, BgmSource::kSamplesPer10Ms> bgm_frame;
    std::array<int16_t, BgmSource::kSamplesPer10Ms> voice_frame;
    std::vector<int16_t> mixed;
    std::vector<int16_t> ducked_bgm;
    std::printf("time_sec,voice_probability,bgm_gain_db,is_ducking\n");
    for (int i = 0; voice.Read10Ms(voice_frame.data()) && bgm.Read10Ms(bgm_frame.data()); i++) {
        if (detector.Process(voice_frame.data(), BgmSource::kChannels)) {
            ducker.NotifyVoice();
        }
        ducker.Process(bgm_frame.data(), BgmSource::kSamplesPer10Ms);
        std::printf("%.2f,%.3f,%.2f,%d\n",
                    i / 100.0,
                    detector.Probability(),
                    ducker.GainDb(),
                    ducker.IsDucking());
        ducked_bgm.insert(ducked_bgm.end(), bgm_frame.begin(), bgm_frame.end());

        for (size_t n = 0; n < bgm_frame.size(); n++) {
            const auto sum = bgm_frame[n] + voice_frame[n];
            mixed.push_back(static_cast<int16_t>(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum));
        }
    }
    WriteWav(argv[3], mixed);
    if (argc == 5) {
        WriteWav(argv[4], ducked_bgm);
    }
    return 0;
}
