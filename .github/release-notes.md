## Fade individual music parts and sound effects

Use `music.fade` to bring a MIDI channel in or out without losing its place. Start a WAV with `audio.start` and use its playback ID with `audio.fade`. A looping effect uses one voice. Fading it to zero stops only that playback. Existing API version 3 games still work.

Close OBS and update the plugin and worker together from the Windows x64 ZIP. The ZIP includes a single-note exercise and instructions for testing in portable OBS.

[Installation](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/how-to/play.md) · [Fade tutorial](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/tutorial/music.md) · [API](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/reference/music.md)

---

## BGMのパートごと、効果音の再生ごとにフェードできます

`music.fade`で演奏位置を保ったままMIDIチャンネルごとに音量を変えられます。`audio.start`でWAVを再生し、返された再生IDを`audio.fade`に渡します。反復中も発音枠は1つです。音量を0まで下げると、その再生だけが止まります。既存のAPI版3のゲームも引き続き使えます。

OBSを終了し、Windows x64版の同じZIPから本体とワーカーを一緒に更新してください。単音の実習と専用OBSでの確認手順を同梱しました。

[導入手順](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/how-to/play.md) · [フェードの実習](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/tutorial/music.md#フェードを試す) · [API](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.9.0/docs/reference/music.md#パートと効果音のフェード)
