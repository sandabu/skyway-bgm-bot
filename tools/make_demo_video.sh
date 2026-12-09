#!/bin/bash
# 録音した声とBGMから、ダッキングの様子が分かるデモ動画を作ります。
# SkyWayには接続せず、ducking_simでBot本体と同じVAD・ダッキングをかけた結果を動画にします。
#
# 動画には上から順に、声の波形・BGMの波形・Botが出力するログが並び、再生位置を示す線が左から右へ動きます。
# 動画と同じ名前で、音声のないGIF(.gif)と、波形だけの画像(.png)も書き出します。
set -euo pipefail

if [ $# -ne 3 ]; then
    echo "make_demo_video.sh <bgm_file> <voice_file> <output.mp4>" >&2
    exit 1
fi
bgm_file=$1
voice_file=$2
output=$3

ducking_sim=$(dirname "$0")/../build/ducking_sim
font=$(fc-match -f '%{file}' 'sans:lang=ja')
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# 1. ダッキングをかけ、ミックスした音声・BGMだけの音声・10msごとの状態(CSV)を得る。
pcm=(-f s16le -ar 48000 -ac 2)
"$ducking_sim" \
    <(ffmpeg -loglevel fatal -stream_loop -1 -i "$bgm_file" "${pcm[@]}" -) \
    <(ffmpeg -loglevel fatal -i "$voice_file" "${pcm[@]}" -) \
    "$work/mixed.wav" "$work/bgm.wav" > "$work/trace.csv"
duration=$(awk 'END { print (NR - 1) / 100 }' "$work/trace.csv")
if [ "$duration" = 0 ]; then
    echo "failed to read the input files." >&2
    exit 1
fi

# 2. ダッキングの開始と終了を、Botが標準出力に出すログと同じ文言の字幕にする。
awk -F, -v duration="$duration" '
function timestamp(sec) {
    return sprintf("%d:%02d:%05.2f", sec / 3600, sec % 3600 / 60, sec % 60)
}
function flush(end) {
    if (text != "") {
        printf "Dialogue: 0,%s,%s,Log,,0,0,0,,{\\pos(40,545)}%s\n", timestamp(start), timestamp(end), text
    }
}
BEGIN {
    print "[Script Info]"
    print "ScriptType: v4.00+"
    print "PlayResX: 1280"
    print "PlayResY: 720"
    print "[V4+ Styles]"
    print "Format: Name, Fontname, Fontsize, PrimaryColour, OutlineColour, BorderStyle, Outline, Shadow, Alignment"
    print "Style: Log,DejaVu Sans Mono,30,&H00FFFFFF,&H00000000,1,0,0,7"
    print "[Events]"
    print "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text"
}
NR > 2 && $4 != is_ducking {
    flush($1)
    # 直近の4行だけを表示する。
    lines[++count] = $4 ? "- Voice detected: BGM down" : "- Silence: BGM up"
    text = ""
    for (i = count > 4 ? count - 3 : 1; i <= count; i++) {
        text = text (text == "" ? "" : "\\N") lines[i]
    }
    start = $1
}
NR > 1 { is_ducking = $4 }
END { flush(duration) }
' "$work/trace.csv" > "$work/log.ass"

# 3. 声とBGMの波形を1枚の画像にする。
# 小さい音も見えるよう、表示用に音量を10dB上げ、振幅は平方根で表示する。
wave="aformat=channel_layouts=mono,volume=10dB,showwavespic=s=1200x170:scale=sqrt:colors"
label="drawtext=fontfile=$font:fontsize=26:fontcolor=white:x=40"
ffmpeg -loglevel error -y -i "$voice_file" -i "$work/bgm.wav" -filter_complex "
    color=c=0x1e1e1e:s=1280x720[background];
    [0:a]$wave=0x4fc3f7[voice];
    [1:a]$wave=0xffb74d[bgm];
    [background][voice]overlay=40:65[tmp];
    [tmp][bgm]overlay=40:305,
    $label:y=22:text='参加者の声',
    $label:y=262:text='BGM',
    $label:y=502:text='BGM Botのログ'
" -frames:v 1 "$work/waves.png"
cp "$work/waves.png" "${output%.*}.png"

# 4. 画像に再生位置の線とログを重ね、ミックスした音声を付けて動画にする。
ffmpeg -loglevel error -y -loop 1 -framerate 30 -i "$work/waves.png" -i "$work/mixed.wav" -filter_complex "
    color=c=white:s=2x430:r=30[playhead];
    [0:v][playhead]overlay=x='40+1200*t/$duration':y=55,
    ass=$work/log.ass
" -t "$duration" -c:v libx264 -pix_fmt yuv420p -c:a aac -b:a 192k "$output"

# 5. 記事に貼れるよう、動画をGIFにする。
ffmpeg -loglevel error -y -i "$output" -filter_complex "
    fps=10,scale=960:-1:flags=lanczos,split[a][b];
    [a]palettegen[palette];
    [b][palette]paletteuse
" "${output%.*}.gif"
