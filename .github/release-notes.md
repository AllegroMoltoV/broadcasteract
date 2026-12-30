## Adjust music and sound effects during play

Open Docks → Broadcasteract and select a game source. Use Music volume and Sound effects volume to adjust that source. OBS saves both settings per source. Muting keeps playback moving and leaves microphone input unchanged.

Game developers can use `audio.bgmVolume(value)` and `audio.seVolume(value)` in `update(dt)`. Each multiplier ranges from 0 to 1 and combines with the streamer's setting. MIDI instruments using WAV samples follow Music volume. Existing API version 3 games work unchanged.

Close OBS before installing the Windows x64 plugin ZIP. Install the plugin and its worker together.

[Installation](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.8.0/docs/how-to/play.md) · [Volume API](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.8.0/docs/reference/music.md)

---

## プレイ中にBGMと効果音を別々に調整できます

OBSの「ドック」→「Broadcasteract」でゲームソースを選び、「BGM音量」「SE音量」を調整します。OBSがゲームソースごとに両方の値を保存します。消音中も再生が進み、マイク入力の判定に影響しません。

ゲーム制作者は`update(dt)`で`audio.bgmVolume(value)`と`audio.seVolume(value)`を使えます。0〜1の倍率を配信者の設定に掛け合わせます。WAV楽器の音量もBGM音量で調整できます。既存のAPI版3のゲームをそのまま使えます。

OBSを終了してWindows x64版の本体ZIPを導入してください。本体とワーカーを一緒に更新してください。

[導入手順](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.8.0/docs/how-to/play.md) · [音量API](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.8.0/docs/reference/music.md)
