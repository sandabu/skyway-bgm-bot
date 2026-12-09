#ifndef BGM_BOT_HPP_
#define BGM_BOT_HPP_

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include <skyway/media/audio/pcm_audio_source.hpp>
#include <skyway/room/room.hpp>

#include "bgm_source.hpp"
#include "ducker.hpp"

// RoomにBGMを流し、他の参加者が話している間はBGMの音量を下げるBotです。
class BgmBot : public skyway::room::interface::Room::EventListener {
public:
    struct Options {
        std::string room_name;
        std::string bgm_path;
        // trueの場合はSFU、falseの場合はP2PでBGMをPublishする
        bool use_sfu = false;
        // 声とみなす発話確率(0〜1)の下限
        float vad_threshold = 0.5f;
        Ducker::Options ducker;
    };

    explicit BgmBot(const Options& options);

    // SkyWayの利用を開始してRoomに入室し、BGMの送信と他の参加者の音声の受信を開始します。
    bool Start(const std::string& app_id, const std::string& secret_key);

    // Roomから退出し、SkyWayの利用を終了します。
    void Stop();

    // Impl skyway::room::interface::Room::EventListener
    void OnStreamPublished(
        std::shared_ptr<skyway::room::interface::RoomPublication> publication) override;

private:
    // BGMをPublishします。
    bool PublishBgm();

    // 音声のPublicationをSubscribeし、受信したPCMを声の検出にかけます。
    void SubscribeAudio(std::shared_ptr<skyway::room::interface::RoomPublication> publication);

    // BGMを10msごとにダッキングしながら送信します。
    void SendBgmLoop();

    Options options_;
    std::shared_ptr<Ducker> ducker_;
    BgmSource bgm_source_;
    std::shared_ptr<skyway::room::Room> room_;
    std::shared_ptr<skyway::room::LocalRoomMember> member_;
    std::shared_ptr<skyway::media::audio::PcmAudioSource> audio_source_;
    std::thread send_thread_;
    std::atomic<bool> is_running_ = false;

    std::mutex subscribe_mtx_;
    std::vector<std::thread> subscribe_threads_;
    std::unordered_set<std::string> subscribed_publication_ids_;
};

#endif  // BGM_BOT_HPP_
