# skyway-bgm-bot

[SkyWay Linux SDK](https://skyway.ntt.com/ja/docs/user-guide/linux-sdk/overview/) で作る、空気を読むBGM Botです。
RoomにBGMを流し、誰かが話している間は自動でBGMの音量を下げます（ダッキング）。

```
                 ┌──────────────── bgm_bot ────────────────┐
ffmpeg ─(PCM)─ パイプ → BgmSource ─→ Ducker ─→ PcmAudioSource::PushPcmData ─→ Room
                                     ↑ NotifyVoice
Room ─→ RemoteAudioStream::Listener::OnTrackData ─→ VoiceDetector (RNNoise)
```

- 送信: `PcmAudioSource` に48kHz・ステレオのPCMを10msごとに渡します。
- 受信: 参加者ごとの音声を `OnTrackData` でPCMとして受け取り、[RNNoise](https://github.com/xiph/rnnoise)（GRUベースのニューラルネットワーク）で声かどうかを判定します。
- 声を検出した10msではBGMの音量を少し下げ、検出しなかった10msでは少し戻します。下げきるまで0.5秒、戻しきるまで3秒です。

## ファイル構成

```
skyway-bgm-bot
├── CMakeLists.txt
├── include/                 SkyWay Linux SDKのヘッダー（リポジトリには含めていません）
├── libs/                    SkyWay Linux SDKのライブラリ（リポジトリには含めていません）
├── src
│   ├── main.cpp             引数と環境変数の読み込み
│   ├── bgm_bot.cpp/hpp      Roomへの入室、BGMのPublish、参加者の音声のSubscribe
│   ├── bgm_source.cpp/hpp   PCMを10msずつ読み込む
│   ├── voice_detector.cpp/hpp  RNNoiseで声を検出する
│   └── ducker.cpp/hpp       BGMの音量を下げる・戻す
└── tools
    ├── ducking_sim.cpp      SkyWayに繋がずにダッキングを試すツール
    └── make_demo_video.sh   ダッキングの様子を動画にするスクリプト
```

## セットアップ

Ubuntu 24.04（amd64）で動作を確認しています。
PCMの入出力を使うため、SkyWay Linux SDKはv4.3.0以降が必要です。

### 1. 必要なパッケージをインストールする

```bash
sudo apt install clang cmake make git unzip ffmpeg libstdc++-12-dev libavcodec-dev libglib2.0-dev libx11-dev
```

ffmpegは、音声ファイルをPCMに変換してBotに渡すために使います。RNNoiseはCMakeが自動で取得します。

### 2. SkyWay Linux SDKを配置する

SDKはこのリポジトリに含めていません。
[skyway/linux-sdk のReleases](https://github.com/skyway/linux-sdk/releases) からzipをダウンロードし、このディレクトリで展開してください。`include/` と `libs/` ができます。

```bash
curl -LO https://github.com/skyway/linux-sdk/releases/download/v4.3.0/skyway-linux-sdk-v4.3.0-amd64.zip
```

```bash
unzip skyway-linux-sdk-v4.3.0-amd64.zip
```

aarch64の場合は `skyway-linux-sdk-v4.3.0-aarch64.zip` を使ってください。

展開後は次のようになります。

```
skyway-bgm-bot
├── include
│   ├── external
│   └── skyway
└── libs
    └── libskyway-linux.a
```

### 3. ビルドする

```bash
cmake -S . -B build
```

```bash
cmake --build build
```

BGM Bot本体の `build/bgm_bot` と、検証用の `build/ducking_sim` ができます。

## 実行

### 1. SkyWayのアプリケーションを用意する

[SkyWayコンソール](https://console.skyway.ntt.com/) でアプリケーションを作成し、アプリケーションIDとシークレットキーを環境変数に設定します。

```bash
export SKYWAY_APP_ID=<アプリケーションID>
```

```bash
export SKYWAY_SECRET_KEY=<シークレットキー>
```

シークレットキーは、ソースコードやリポジトリに書き込まないでください。
このBotは開発用の `Context::SetupForDev` を使っています。本番環境では、サーバーで発行したSkyWay Auth Tokenを `Context::Setup` に渡してください。

### 2. BGMを用意する

BGMの音源はこのリポジトリに含めていません。利用規約を確認のうえ、お手元で用意してください。
ffmpegが読み込める形式（mp3、wavなど）であれば使えます。

### 3. Botを起動する

Botは48kHz・ステレオ・16bitの生のPCMを読み込みます。音声ファイルはffmpegでPCMに変換し、パイプで渡してください。

```bash
ffmpeg -loglevel fatal -stream_loop -1 -i <bgm_file> -f s16le -ar 48000 -ac 2 - | ./build/bgm_bot <room_name> /dev/stdin
```

同じアプリケーションIDで、同じ名前のRoomにブラウザなどから入室すると、BGMが聞こえます。

- `-stream_loop -1` で曲を無限に繰り返します。
- PCMにはヘッダーがないため、`-ar 48000 -ac 2` を変えると音程や音が崩れます。
- Botが10msごとに読み込むペースに合わせてffmpegが待たされるので、`-re` は不要です。
- `-loglevel fatal` は、Botが先に終了したときにffmpegが出す「Broken pipe」の表示を抑えるためのものです。入力ファイルが開けない場合のエラーは表示されます。
- `Ctrl+C` で退出します。

| オプション | 既定値 | 説明 |
| --- | --- | --- |
| `--sfu` | P2P | BGMをSFUでPublishする |
| `--volume-db` | -12 | 誰も話していないときのBGMの音量 (dB、0以下) |
| `--duck-db` | -18 | 誰かが話している間、さらに下げる量 (dB) |
| `--vad-threshold` | 0.5 | 声とみなす発話確率の下限 (0〜1) |

## SkyWayに繋がずにダッキングを試す

`ducking_sim` は、話し声のPCMを「受信した音声」とみなしてBot本体と同じVAD・ダッキングにかけ、BGMとミックスしたWAVを書き出します。
SkyWayのアプリケーションは不要です。
標準出力には10msごとの発話確率・BGMのゲイン・ダッキング中かどうかがCSVで出力されるので、パラメーターの調整やグラフ作成に使えます。
入力は2つあるので、bashのプロセス置換で渡します。

```bash
./build/ducking_sim <(ffmpeg -loglevel fatal -stream_loop -1 -i <bgm_file> -f s16le -ar 48000 -ac 2 -) <(ffmpeg -loglevel fatal -i <voice_file> -f s16le -ar 48000 -ac 2 -) mixed.wav > trace.csv
```

4つ目の引数にパスを渡すと、ダッキングしたBGMだけのWAVも書き出します。

### デモ動画を作る

`tools/make_demo_video.sh` は、`ducking_sim` の結果を動画にします。
声の波形・BGMの波形・Botが出力するログが上から順に並び、再生位置を示す線が動きます。音声は声とBGMをミックスしたものです。
動画と同じ名前で、音声のないGIF（`.gif`）と、波形だけの画像（`.png`）も書き出します。

```bash
./tools/make_demo_video.sh <bgm_file> <voice_file> demo.mp4
```

- 動画の長さは `<voice_file>` の長さになります。BGMだけが流れる様子を見せるには、話す前後に無言の時間を入れて録音してください。
- 日本語フォントと DejaVu Sans Mono が必要です。

## 実装上のポイント

- **`audio_backend` は `kNone`**: `PcmAudioSource` はオーディオバックエンドを使わない設定でのみ利用できます。
- **OpusのDTXを無効にする**: SDKは既定でOpusのDTXを有効にします。BGMでは音量を下げた区間や静かな部分が途切れる原因になるため、`codec_capabilities` で `use_dtx = false` を指定しています。
- **イベントリスナーからのSubscribeは別スレッドで行う**: `OnStreamPublished` の中から直接SkyWayを操作することはできません。

## 既知の制限

- BGMはモノラルで送信されます。左右の広がりが大きい曲はモノラル化で音が痩せるため、左右の差が小さい曲が向いています。libwebrtcは受信側のSDPに `stereo=1` がある場合のみステレオでエンコードしますが、SDKの公開APIにはこれを指定する手段がありません。
- RNNoiseは音量によらず声らしさを判定し、ピアノのような倍音のある楽音や大きめの定常ノイズも声と判定します。
  - 参加者のスピーカーからBGMがマイクに回り込むと、わずかな回り込みでもBGM自身に反応して音量が下がります。参加者はヘッドホンを使ってください。
  - 参加者側で音楽が鳴っている場合は、BGMが下がったままになります。
- 48kHz・16bit以外で届く音声（Opus以外のコーデック）は声の検出の対象外です。
