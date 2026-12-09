#ifndef BGM_SOURCE_HPP_
#define BGM_SOURCE_HPP_

#include <cstdint>
#include <string>

// 48kHz・ステレオ・16bitの生のPCMを、ファイルやパイプから10msずつ取り出すクラスです。
// 音声ファイルのデコードは行わないため、ffmpeg等でPCMに変換したものを渡してください。
class BgmSource {
public:
    static constexpr int kSampleRate     = 48000;
    static constexpr int kChannels       = 2;
    static constexpr int kFramesPer10Ms  = kSampleRate / 100;
    static constexpr int kSamplesPer10Ms = kFramesPer10Ms * kChannels;

    BgmSource() = default;
    ~BgmSource();
    BgmSource(const BgmSource&)            = delete;
    BgmSource& operator=(const BgmSource&) = delete;

    // PCMの読み込み元を開きます。標準入力から読み込む場合は/dev/stdinを指定してください。
    bool Open(const std::string& path);

    // 10ms分のPCM(kSamplesPer10Ms個のサンプル)を読み込みます。
    // 読み込み元が終端に達した、もしくは失敗した場合はfalseを返します。
    bool Read10Ms(int16_t* samples);

private:
    int fd_ = -1;
};

#endif  // BGM_SOURCE_HPP_
