# 標準MIDIの単音を鳴らしてパートを増やす

[フェードの実習](#フェードを試す)でも同じ単音素材を使います。

Windows x64用の[Broadcasteract v0.9.1](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.9.1)を使います。API版3のまま演奏を追加できます。外部音源やマイク、MIDI機器は不要です。

完成例をすぐ試すには、本体ZIPを展開し、`broadcasteract/docs/tutorial/MidiLab.bactgame`を[専用OBSで開きます](#専用obsで確認する)。約8秒で終了します。完成例は本体ZIPに収録し、ソースからも次の手順で作れます。

## 編集用のファイルを作る

Python 3.13の標準ライブラリだけを使います。[music.py](music.py)を空の作業フォルダーにコピーし、そこでPowerShellを開きます。

```powershell
py -3.13 music.py
```

`MidiLab`に完成例と編集用の`source`ができます。再生成には新しい作業フォルダーを使います。編集後の梱包は[手順4](#4-ゲームを梱包する)で行います。

## 1. 標準音色で始める

`source/main.js`の`update(dt)`で、最初の更新だけ演奏を開始します。毎回呼ぶと先頭に戻ります。次の例は1番だけを繰り返す最小の呼び出しです。

```js
if (frame === 1) music.play("stage.mid", {loop:true, parts:[1]});
```

`music/stage.mid`には1秒ごとに同じ高さの単音を入れました。1番が先頭、3番が0.5秒後に鳴ります。各音の長さは0.3秒です。標準音色だけを使う場合、楽器の定義とWAVを省けます。

## 2. 同じ再生位置でパートを加える

完成例では最初の呼び出しに`tones:{1:"Soft", 3:"Lead"}`も指定します。`parts`で最初に鳴らす[パート](../reference/term.md)を選び、`tones`で音色を選びます。番号は1から数えるMIDIチャンネルです。

```js
if (frame === 60) music.enable(3, true);
```

3番が次の打鍵から加わり、1番の合間にLeadが鳴ります。自作のMIDIにも参加後の打鍵を入れてください。1番だけのデータで3番を有効にしても音は増えません。

## 3. 3番をWAV楽器に替える

`source/manifest.json`の最上位にある楽器定義です。

```json
{"music":{"tones":{"pipe":{"sample":"pipe.wav","rootNote":81,"loopStart":0,"loopEnd":2400}}}}
```

`audio/pipe.wav`は880 Hzの単音です。原音の高さをMIDI番号81として、48 kHzのPCMの先頭から2400フレーム分を反復します。自分の単音に替えるときは基準音と長さを合わせます。反復が不要なら`loopStart`と`loopEnd`を両方外します。

```js
if (frame === 120) music.play("stage.mid", {loop:true, parts:[1,3], tones:{1:"Soft", 3:"pipe"}});
if (frame === 180) music.enable(3, false);
if (frame === 210) music.stop();
```

音色を替えるために120更新目で先頭から再生し直します。180更新目で3番だけを外し、210更新目で演奏を止めます。240更新目に`game.end()`で終了します。[演奏API](../reference/music.md)に音量、対応形式、発音数と容量の制約があります。

## 4. ゲームを梱包する

`MidiLab/source`を開き、次の4項目を選んで[ZIPに圧縮](../how-to/distribute.md)します。親の`source`を含めず、拡張子を含む名前を`MyMidi.bactgame`に変更します。

- `manifest.json`
- `main.js`
- `music/`の中に`stage.mid`
- `audio/`の中に`pipe.wav`

`music.py`と説明書をゲームに入れないでください。実習のコード、生成した単音WAVと非楽曲のMIDIデータを[GPL-2.0-or-later](../../LICENSE)で提供します。改変・再配布時に著作権表示とライセンスを保持し、変更内容と日付を明記してください。配布時には対応するソースと生成スクリプト、ライセンスをゲームの外に添えます。差し替える素材の利用条件も確認してください。

## フェードを試す

本体v0.9.0以降を使います。同梱の完成例にフェードを追加しましょう。[専用OBSの準備手順1〜2](#専用obsで確認する)に沿って新しいフォルダーに本体を導入し、起動前に次の作業をします。

1. 本体ZIP内の`broadcasteract/docs/tutorial/music.py`を使って[編集用のファイルを作ります](#編集用のファイルを作る)。
2. `MidiLab/source/main.js`全体を次のコードに置き換え、UTF-8で保存します。マニフェスト、MIDI、WAVはそのまま使います。

```js
// SPDX-License-Identifier: GPL-2.0-or-later
let frame = 0, wind;
function start() {}
function update(dt) {
  ++frame;
  if (frame === 1) {
    music.play("stage.mid", {loop:true, parts:[1,3], tones:{1:"Soft",3:"Lead"}});
    music.fade(1, 0, 0);
  }
  if (frame === 4) music.fade(1, 1, 1);
  if (frame === 61) music.fade(1, 0, 1);
  if (frame === 121) {
    music.stop();
    wind = audio.start("pipe.wav", true, 0);
    audio.fade(wind, 0.4, 1);
  }
  if (frame === 166) audio.fade(wind, 0, 1);
  if (frame === 181) audio.fade(wind, 0.4, 0.5);
  if (frame === 196) audio.fade(wind, 0, 0.5);
  if (frame === 240) game.end();
}
function render() {
  draw.text(frame <= 60 ? "Soft in" : frame <= 120 ? "Soft out" :
            frame <= 165 ? "SE in" : frame <= 195 ? "Reverse" :
            frame <= 210 ? "SE out" : "Stop", 32, 72, 52);
}
function stop() {}
```

3. `MidiLab/source`でPowerShellを開き、次のコマンドで新しいゲームを作ります。

```powershell
py -3.13 -m zipfile -c ..\Fade.bactgame manifest.json main.js music audio
```

4. [専用OBSで確認する手順3〜5](#専用obsで確認する)で`MidiLab/Fade.bactgame`を選びます。最初の4秒間で1番のSoftだけが出入りし、3番のLeadが同じ間隔で鳴ります。次に風音の代わりに50ミリ秒の単音を1枠で繰り返します。音が小さくなって再び大きくなり、最後に消えて止まります。時間は目安です。

自動確認には[同梱ツールの手順](../how-to/local.md#midilabを自動確認する)を使います。起動前の専用OBSを複製し、`--game`の値を作成した`Fade.bactgame`の絶対パスに替えます。初回・再開とも240更新で自然終了し、画面が`Soft in` → `Soft out` → `SE in` → `Reverse` → `SE out` → `Stop`の順に進みます。撮影間隔によって短い表示を撮り逃す場合は`--capture-interval 0.2`を追加します。自動確認で録音は行いません。[発音枠と停止の条件](../reference/music.md#パートと効果音のフェード)も確認してください。

## 専用OBSで確認する

1. [OBS Studio 33.0.3のWindows x64用ZIP](https://github.com/obsproject/obs-studio/releases/tag/33.0.3)を新しいフォルダーに展開し、`bin`と同じ階層に空の`portable_mode.txt`を作ります。拡張子の重複に注意してください。
2. 本体ZIPをその階層の`plugins`に展開します。`plugins/broadcasteract/`直下に同じZIPの`broadcasteract.dll`と`broadcasteract-worker.exe`が並ぶことを確認します。
3. `bin/64bit/obs64.exe`を起動し、初回設定を閉じます。ソースの「＋」→「Broadcasteract」で追加し、「ゲームパッケージ」で完成例または自作のファイルを選びます。プロパティを閉じます。
4. 低い音量でヘッドホンを使い、音声ミキサーの「オーディオの詳細プロパティ」で対象の音声モニタリングを「モニターのみ (出力はミュート)」にします。マイクやデスクトップ音声のモニターは不要です。
5. 「ドック」→「Broadcasteract」で対象を選び、「ゲーム開始」を押します。終了後にもう一度開始し、同じ順で鳴ることを確認します。

| ゲーム内の時間 | 画面 | 聞こえる音 |
| --- | --- | --- |
| 0〜2秒 | Soft | 1秒ごとに1音 |
| 2〜4秒 | Soft + Lead | 合間に輪郭のある音 |
| 4〜6秒 | Soft + WAV | 合間の音が滑らかな単音に変わる |
| 6〜7秒 | Soft | 1番のみ |
| 7〜8秒 | Stop | 無音の後に画面が消える |

任意で[同梱ツールを使って初回と再開を自動確認](../how-to/local.md#midilabを自動確認する)できます。自動確認で音声は録音されません。

画面表示はゲームの更新回数に基づきます。負荷により演奏との時間差が生じます。無音ならミキサーのメーター、ミュート、モニタリングデバイスを確認します。開始直後に止まったらOBSの「ヘルプ」→「ログファイル」で現在のログを開きます。`detail=update`なら最初に`music/stage.mid`の梱包漏れとファイル名を調べます。[その他の診断](../reference/music.md#対応形式と診断)も参照してください。
