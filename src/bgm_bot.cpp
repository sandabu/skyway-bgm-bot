#include "bgm_bot.hpp"

#include <array>
#include <chrono>
#include <iostream>

#include <skyway/context.hpp>
#include <skyway/media/stream/interface/remote/remote_audio_stream.hpp>
#include <skyway/media/stream_factory.hpp>

#include "voice_detector.hpp"


namespace {

// 受信したPCMを声の検出にかけ、声が含まれていればDuckerに通知するリスナーです。
class VoiceListener : public skyway::media::stream::interface::remote::RemoteAudioStream::Listener {
public:
    VoiceListener(std::shared_ptr<Ducker> ducker, float vad_threshold)
        : ducker_(std::move(ducker)), detector_(vad_threshold) {}

    // Impl skyway::media::stream::interface::remote::RemoteAudioStream::Listener
    void OnTrackData(const skyway::media::audio::interface::AudioFrame& frame) override {
        // Opusで受信した音声は48kHz・16bit・10msで通知される。
        if (frame.sample_rate != VoiceDetector::kSampleRate || frame.bits_per_sample != 16 ||
            frame.samples_per_channel != VoiceDetector::kFramesPer10Ms) {
            return;
        }
        if (detector_.Process(static_cast<const int16_t*>(frame.buffer), frame.channels)) {
            ducker_->NotifyVoice();
        }
    }

private:
    std::shared_ptr<Ducker> ducker_;
    VoiceDetector detector_;
};

}  // namespace

BgmBot::BgmBot(const Options& options)
    : options_(options), ducker_(std::make_shared<Ducker>(options.ducker)) {}

bool BgmBot::Start(const std::string& app_id, const std::string& secret_key) {
    if (!bgm_source_.Open(options_.bgm_path)) {
        return false;
    }

    skyway::Context::SkyWayOptions context_options{};
    context_options.log_level = skyway::domain::LogLevel::kWarn;
    // PcmAudioSourceによるPCMの入力は、オーディオバックエンドを使用しない場合のみ利用できる。
    context_options.audio_backend = skyway::media::AudioBackendType::kNone;
    // 本番環境ではContext::Setupを使用してください。
    if (!skyway::Context::SetupForDev(app_id, secret_key, nullptr, context_options)) {
        std::cerr << "- [Error] setup failed." << std::endl;
        return false;
    }

    skyway::room::interface::RoomInitOptions room_init;
    room_init.name = options_.room_name;
    room_          = skyway::room::Room::FindOrCreate(room_init);
    if (!room_) {
        std::cerr << "- [Error] room failed." << std::endl;
        Stop();
        return false;
    }

    member_ = room_->Join(skyway::room::interface::RoomMemberInitOptions{});
    if (!member_) {
        std::cerr << "- [Error] room join failed." << std::endl;
        Stop();
        return false;
    }
    std::cout << "- Joined: Room " << options_.room_name << " / Member " << member_->Id()
              << std::endl;

    if (!PublishBgm()) {
        Stop();
        return false;
    }
    room_->AddEventListener(this);
    for (auto& publication : room_->Publications()) {
        SubscribeAudio(publication);
    }
    return true;
}

void BgmBot::Stop() {
    is_running_ = false;
    if (send_thread_.joinable()) {
        send_thread_.join();
    }
    if (room_) {
        room_->RemoveEventListener(this);
    }
    std::vector<std::thread> subscribe_threads;
    {
        std::lock_guard<std::mutex> lg(subscribe_mtx_);
        subscribe_threads.swap(subscribe_threads_);
    }
    for (auto& thread : subscribe_threads) {
        thread.join();
    }
    if (member_) {
        member_->Leave();
    }
    skyway::Context::Dispose();
}

// Impl skyway::room::interface::Room::EventListener
void BgmBot::OnStreamPublished(
    std::shared_ptr<skyway::room::interface::RoomPublication> publication) {
    // イベントリスナーからSkyWayの操作を行う場合は別スレッドで実行する必要がある。
    std::lock_guard<std::mutex> lg(subscribe_mtx_);
    subscribe_threads_.emplace_back(
        [this, publication = std::move(publication)] { SubscribeAudio(publication); });
}

bool BgmBot::PublishBgm() {
    skyway::media::audio::interface::PcmAudioSource::Options source_options{
        BgmSource::kSampleRate, BgmSource::kChannels};
    audio_source_ = skyway::media::audio::PcmAudioSource::Create(source_options);
    if (!audio_source_) {
        std::cerr << "- [Error] pcm audio source failed." << std::endl;
        return false;
    }
    auto stream = skyway::media::StreamFactory::CreateAudioStream(audio_source_);

    skyway::room::interface::LocalRoomMember::PublicationOptions publication_options{};
    publication_options.type = options_.use_sfu ? skyway::domain::PublicationType::kSFU
                                                : skyway::domain::PublicationType::kP2P;
    // SDKは既定でOpusのDTX(無音区間の送信を間引く機能)を有効にする。
    // BGMではダッキングで音量を下げた区間や曲の静かな部分が途切れる原因になるため、明示的に無効にする。
    skyway::room::Codec opus;
    opus.mime_type          = "audio/opus";
    opus.parameters.use_dtx = false;
    publication_options.codec_capabilities.push_back(opus);

    auto publication = member_->Publish(stream, publication_options);
    if (!publication) {
        std::cerr << "- [Error] publish failed." << std::endl;
        return false;
    }
    std::cout << "- BGM Published: " << publication->Id() << " ("
              << skyway::domain::ToString(publication_options.type) << ")" << std::endl;

    is_running_  = true;
    send_thread_ = std::thread([this] { SendBgmLoop(); });
    return true;
}

void BgmBot::SubscribeAudio(std::shared_ptr<skyway::room::interface::RoomPublication> publication) {
    if (publication->ContentType() != skyway::domain::ContentType::kAudio ||
        publication->Publisher()->Id() == member_->Id()) {
        return;
    }
    {
        // 入室直後は、既存のPublicationの列挙とOnStreamPublishedで同じPublicationが届くことがある。
        std::lock_guard<std::mutex> lg(subscribe_mtx_);
        if (!subscribed_publication_ids_.insert(publication->Id()).second) {
            return;
        }
    }

    auto subscription = member_->Subscribe(
        publication->Id(), skyway::room::interface::LocalRoomMember::SubscriptionOptions{});
    if (!subscription) {
        std::cerr << "- [Error] subscribe failed: " << publication->Id() << std::endl;
        return;
    }
    auto stream =
        std::dynamic_pointer_cast<skyway::media::stream::interface::remote::RemoteAudioStream>(
            subscription->Stream());
    if (!stream) {
        std::cerr << "- [Error] remote audio stream not available: " << publication->Id()
                  << std::endl;
        return;
    }
    stream->RegisterListener(std::make_shared<VoiceListener>(ducker_, options_.vad_threshold));
    std::cout << "- Listening: Member " << publication->Publisher()->Id() << std::endl;
}

void BgmBot::SendBgmLoop() {
    std::array<int16_t, BgmSource::kSamplesPer10Ms> frame;
    auto is_ducking = false;
    auto next       = std::chrono::steady_clock::now();
    while (is_running_) {
        if (!bgm_source_.Read10Ms(frame.data())) {
            std::cerr << "- [Error] BGM input ended." << std::endl;
            return;
        }
        ducker_->Process(frame.data(), BgmSource::kSamplesPer10Ms);
        audio_source_->PushPcmData(frame.data());

        if (is_ducking != ducker_->IsDucking()) {
            is_ducking = ducker_->IsDucking();
            std::cout << (is_ducking ? "- Voice detected: BGM down" : "- Silence: BGM up")
                      << std::endl;
        }

        // PushPcmDataは10msごとに呼び出す必要がある。
        next += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next);
    }
}
