# 自作のゲームZIPを専用OBSで試す

API版3のゲームを2回起動し、初回と再開後のゲーム更新と画面を比較する。Windows x64 版 OBS Studio 33.0.3 と Broadcasteract v0.3.0 で検証する。ゲーム固有の得点や当たり判定の確認には保存画像を使う。

## 準備

1. Broadcasteract のソース一式を取得し、リポジトリのルートで PowerShell を開く。Python 3.13 の仮想環境に Pillow 13.0.0 を導入する。
2. OBS の ZIP を新しいフォルダーに展開し、直下に空の `portable_mode.txt` を置く。通常版の本体 ZIP をその中の `plugins` に展開し、`plugins/broadcasteract/broadcasteract.dll` を確認する。起動前の状態を原本として保存する。
3. 試行ごとに原本を複製する。以下の例で使う複製先は `D:\Probe\silent` と `D:\Probe\sound`。既存の `config` や試験結果があるフォルダーを指定すると、起動前に処理を中止する。
4. [ゲームZIP](../reference/game.md) を用意する。映像入力がある場合、透明な背景に不透明な部分を描いた PNG を用意する。ほかのゲームを停止し、試験を順番に実行する。

## 実行例

```powershell
py -3.13 -m venv .venv
.venv\Scripts\python.exe -m pip install Pillow==13.0.0
.venv\Scripts\python.exe tests/local.py --obs D:\Probe\silent --game D:\Probe\Example.zip --png D:\Probe\avatar.png
.venv\Scripts\python.exe tests/local.py --obs D:\Probe\sound --game D:\Probe\Example.zip --png D:\Probe\avatar.png --tone-at 2
```

- `--obs` に試験専用の複製先を指定する。配信や録画を開始せず、試験終了時に起動した OBS を閉じる。
- 映像入力があるゲームにだけ `--png` を指定する。映像入力の ID にシーン `Motion` を割り当て、画像ソース `Player` を左から右へ移動する。手動表示のゲームでは、表示位置をゲームが決める。
- 音声入力があるゲームで `--tone-at` を省くと音声入力が未割り当てになる。指定した場合、音声入力の ID にメディアソース `Tone` を割り当てる。各回の実行中表示を検出してから指定秒数後に `tests/tone.aac` のミュートを1秒間解除する。時刻の基準は実時間で、ゲーム内時間と異なる。
- 入力のないゲームでは両方の指定を省く。

## 音声入力と反応を区別する例

次のファイルをゲームZIPの直下に入れ、上の2通りの指定で比較する。左右の中央に不透明な部分がくるよう、中央が不透明な円形の PNG を使う。`RECEIVED` は音声ブロックを1回以上受けた状態を表す。`ACTION` はピークが0を超えたときにゲームが起こす反応である。ミュート中に `RECEIVED` と `WAIT` が同時に出る場合もある。

`manifest.json`

```json
{"name":"Example","version":"1","author":"Example","apiVersion":3,"width":1280,"height":720,
 "inputs":{"face":{"type":"video"},"voice":{"type":"audio"}}}
```

`main.js`

```js
let mic, face, received, action, right;
function start() {
  mic = input("voice");
  face = input("face");
  received = action = false;
}
function update() {
  const level = mic.levels();
  if (level.available) received = true;
  if (level.peak > 0) action = true;
  right = face.alphaAt(960, 360) >= 0.5;
}
function render() {
  draw.text(received ? "RECEIVED" : "NO INPUT", 20, 20, 50);
  draw.text(action ? "ACTION" : "WAIT", 20, 90, 50);
  draw.text(right ? "RIGHT" : "LEFT", 20, 160, 50);
}
function stop() {}
```

## 結果の読み方

試験スクリプトが「ゲーム開始」(`start`) と「ゲーム停止」(`stop`) を順に操作する。`run=1` が初回、`run=2` が再開後の記録である。ゲームが自ら終了した場合は `natural-end` と記録する。

`tests/local.py` は起動する専用 OBS にだけ `ACT_AUDIO_DIAGNOSTICS=1` を渡す。診断対応の本体で [音声入力の診断](../reference/api2.md#制作時の音声入力の診断) を参照する。上の例で未割り当てなら `unassigned`、ミュート中の無音を受信すると `silent`、解除後に音量が上がると `signal` が出る。公開版 v0.3.0 で確認できるのはゲームの表示と操作ログまで。

専用 OBS の `act-test/frames` にある画像と `config/obs-studio/logs` のログを参照する。`act-test/inputs.json` に入力 ID と割り当て先を記録する。ログの `ACT local` で実行番号と操作を追い、各撮影要求に続く `ACT captured` で画像を特定する。各回の開始から約0.5秒後と、移動から0.5秒以上経過した時点で撮影する。上の音声比較例では両条件とも約2.5秒後に2枚目を撮る。開始直後の基準値 0 は本体の開始処理に基づく。終了時の実測値は各回の `Broadcasteract session status=0 updates=...` から取得する。

終了コード 0 は、両方の実行で更新数が増え、操作前後の画像を復号し、停止と OBS の正常終了を確認したことを示す。操作完了前の自然終了では未完了の操作を報告する。音源の操作記録だけでは、音声入力の受信とゲームの反応を確定できない。[音量の表示例](../tutorial/api2.md#マイクの音量を表示する) で `available` と音量を確認し、得点や表示の変化を別に比較する。画面から判別できない項目は未確認とする。
