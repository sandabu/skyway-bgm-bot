#include <getopt.h>
#include <signal.h>

#include <cstdlib>
#include <iostream>

#include "bgm_bot.hpp"

namespace {

void PrintUsage() {
    const BgmBot::Options defaults;
    std::cerr << "bgm_bot [OPTIONS] <room_name> <pcm_path>\n"
              << "\n"
              << "pcm_path: raw PCM (48kHz, stereo, s16le). Use /dev/stdin to read from a pipe.\n"
              << "\n"
              << "OPTIONS:\n"
              << "  --sfu                   Publish BGM via SFU (default: P2P)\n"
              << "  --volume-db <dB>        BGM volume while nobody is speaking, 0 or less (default: "
              << defaults.ducker.volume_db << ")\n"
              << "  --duck-db <dB>          Additional attenuation while someone is speaking (default: "
              << defaults.ducker.duck_db << ")\n"
              << "  --vad-threshold <p>     Voice probability threshold, 0 to 1 (default: "
              << defaults.vad_threshold << ")" << std::endl;
}

}  // namespace

int main(int argc, char* argv[]) {
    enum OptionId {
        kSfu = 1,
        kVolumeDb,
        kDuckDb,
        kVadThreshold,
    };
    const option long_options[] = {
        {"sfu", no_argument, nullptr, kSfu},
        {"volume-db", required_argument, nullptr, kVolumeDb},
        {"duck-db", required_argument, nullptr, kDuckDb},
        {"vad-threshold", required_argument, nullptr, kVadThreshold},
        {nullptr, 0, nullptr, 0},
    };

    BgmBot::Options options;
    int option_id = 0;
    while ((option_id = getopt_long(argc, argv, "", long_options, nullptr)) != -1) {
        switch (option_id) {
            case kSfu:
                options.use_sfu = true;
                break;
            case kVolumeDb:
                options.ducker.volume_db = std::strtof(optarg, nullptr);
                break;
            case kDuckDb:
                options.ducker.duck_db = std::strtof(optarg, nullptr);
                break;
            case kVadThreshold:
                options.vad_threshold = std::strtof(optarg, nullptr);
                break;
            default:
                PrintUsage();
                return -1;
        }
    }
    if (argc - optind != 2) {
        PrintUsage();
        return -1;
    }
    options.room_name = argv[optind];
    options.bgm_path  = argv[optind + 1];

    // SkyWayのAppIdとSecretKeyを環境変数から取得します。
    const char* app_id     = getenv("SKYWAY_APP_ID");
    const char* secret_key = getenv("SKYWAY_SECRET_KEY");
    if (!app_id || !secret_key) {
        std::cerr << "Please set SKYWAY_APP_ID and SKYWAY_SECRET_KEY environment variables."
                  << std::endl;
        return -1;
    }

    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);

    BgmBot bot(options);
    if (!bot.Start(app_id, secret_key)) {
        return -1;
    }

    std::cout << "- Press Ctrl+C to leave..." << std::endl;
    int received_signal = 0;
    sigwait(&signals, &received_signal);

    bot.Stop();
    return 0;
}
