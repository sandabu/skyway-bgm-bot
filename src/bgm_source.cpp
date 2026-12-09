#include "bgm_source.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <iostream>

BgmSource::~BgmSource() {
    if (fd_ >= 0) {
        close(fd_);
    }
}

bool BgmSource::Open(const std::string& path) {
    fd_ = open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        std::cerr << "- [Error] failed to open: " << path << std::endl;
        return false;
    }
    return true;
}

bool BgmSource::Read10Ms(int16_t* samples) {
    // パイプからの読み込みは要求したサイズより少なく返ることがあるため、10ms分がそろうまで繰り返す。
    auto* buffer     = reinterpret_cast<char*>(samples);
    size_t remaining = kSamplesPer10Ms * sizeof(int16_t);
    while (remaining > 0) {
        const auto n = read(fd_, buffer, remaining);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return false;
        }
        buffer += n;
        remaining -= static_cast<size_t>(n);
    }
    return true;
}
