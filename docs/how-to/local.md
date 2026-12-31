# 自作のゲームパッケージを専用OBSで試す

標準MIDIの音を聞くには、[演奏実習の手動手順](../tutorial/music.md#専用obsで確認する)を試す。初回と再開の画面を比べたい場合だけ、次の自動確認を使う。

## MidiLabを自動確認する

v1.0.0の本体ZIPに実習用のツールと完成例が入っている。ソースZIPは不要。

1. [演奏実習の手順1〜2](../tutorial/music.md#専用obsで確認する)で専用OBSを準備し、起動前のフォルダーを原本として残す。手動で使った環境とは別に用意する。
2. 原本を新しいフォルダーに丸ごと複製する。以下の例では複製先を `D:\Probe\MidiLab` とする。`bin`、`plugins`、`portable_mode.txt` が直下にあり、`config` と `act-test` がない状態で使う。再試行にも新しい複製先を使う。
3. Python 3.13を用意し、任意の作業フォルダーでPowerShellを開く。最初の2行は仮想環境を作るときだけ実行する。複製先に合わせて `$obs` を変更する。

```powershell
py -3.13 -m venv .venv
.\.venv\Scripts\python.exe -m pip install Pillow==13.0.0
$obs = 'D:\Probe\MidiLab'
$plugin = "$obs\plugins\broadcasteract"
.\.venv\Scripts\python.exe "$plugin\tests\local.py" --obs "$obs" --game "$plugin\docs\tutorial\MidiLab.bactgame" --wait-end 14
```

ツールが専用OBSを起動し、各回の自然終了を最長14秒待ち、2回の実行後にOBSを閉じる。合格の目安は終了コード0と、複製先の `act-test/runs.json` にある2件とも `updates` が240、`end` が `natural-end` になること。`act-test/frames` の画像で両回の表示を[実習の表](../tutorial/music.md#専用obsで確認する)と比べる。

音声を録音しないため、音色や無音の確認には手動手順を使う。入力のない実習に `--png` と `--tone-at` は不要。本体ZIPに音声入力試験用の `tone.aac` と画像一覧用の `gallery.py` は含まれない。

## 自作ゲームを入力付きで試す

API版3のゲームを2回起動し、初回と再開後のゲーム更新と画面を比較する。Windows x64 版 OBS Studio 33.0.3 と Broadcasteract v1.0.0 を使う。ゲーム固有の得点や当たり判定の確認には保存画像を使う。

## 準備

1. [v1.0.0 の本体 ZIP](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v1.0.0) を取得する。[同じ版のソースZIP](https://github.com/AllegroMoltoV/broadcasteract/archive/refs/tags/v1.0.0.zip)を取得する。展開後、`tests` フォルダーのある階層で PowerShell を開く。Python 3.13 の仮想環境に Pillow 13.0.0 を導入する。
2. [OBS の Windows x64 用 ZIP](https://github.com/obsproject/obs-studio/releases/tag/33.0.3) をモジュールも含めてすべて新しいフォルダーに展開し、直下に空の `portable_mode.txt` を置く。通常版の本体 ZIP をその中の `plugins` に展開し、`plugins/broadcasteract/broadcasteract.dll` を確認する。起動前の状態を原本として保存する。
3. 試行ごとに原本を複製する。以下の例で使う複製先は `D:\Probe\silent` と `D:\Probe\sound`。既存の `config` や試験結果があるフォルダーを指定すると、起動前に処理を中止する。
4. [ゲームパッケージ](../reference/game.md) を用意する。映像入力がある場合、透明な背景に不透明な部分を描いた PNG を用意する。ほかのゲームを停止し、試験を順番に実行する。

音声入力の試験と画像一覧の作成にはこの手順と同じ版の `tests` フォルダーを使う。仮想環境の準備後に `.venv\Scripts\python.exe tests/local.py --help` で `--wait-end` の記載を確認する。

## 実行例

次の例は映像入力と音声入力を両方宣言したゲームを使う。映像入力だけなら1回目のコマンドまで実行する。[最初のゲーム](../tutorial/first-game.md)のタイマーには入力がないので、1回目のコマンドから `--png D:\Probe\avatar.png` を外す。

```powershell
py -3.13 -m venv .venv
.venv\Scripts\python.exe -m pip install Pillow==13.0.0
.venv\Scripts\python.exe tests/local.py --obs D:\Probe\silent --game D:\Probe\Example.bactgame --png D:\Probe\avatar.png
.venv\Scripts\python.exe tests/local.py --obs D:\Probe\sound --game D:\Probe\Example.bactgame --png D:\Probe\avatar.png --tone-at 2
```

- `--obs` に試験専用の複製先を指定する。配信や録画を開始せず、試験終了時に起動した OBS を閉じる。
- 映像入力があるゲームにだけ `--png` を指定する。映像入力の ID にシーン `Motion` を割り当て、画像ソース `Player` を左から右へ移動する。手動表示のゲームでは、表示位置をゲームが決める。
- 音声入力があるゲームで `--tone-at` を省くと音声入力が未割り当てになる。指定した場合、音声入力の ID にメディアソース `Tone` を割り当てる。各回の実行中表示を検出してから指定秒数後に `tests/tone.aac` のミュートを1秒間解除する。時刻の基準は実時間で、ゲーム内時間と異なる。
- 入力のないゲームでは両方の指定を省く。

## ミスで終了するゲームを試す

頭でボールを跳ね返すゲームを例にする。最初の球が中央、次の球が右に落ちると想定する。新しい複製先 `D:\Probe\volley` と完成したゲームパッケージを使う。1280×720 の透過 PNG に頭の中心を左右の中央、頭頂を上から約340 px の位置に描く。

```powershell
.venv\Scripts\python.exe tests/local.py --obs D:\Probe\volley --game D:\Probe\Volley.bactgame --png D:\Probe\player.png --move 1.65 -230 --move 1.65 160 --wait-end 12 --capture-interval 0.32
```

- `--move 秒 X` で各回に1回だけ画像を横に移動する。1組なら両回に適用し、2組なら初回、再開後の順に使う。指定時は PNG の余白と大きさを保ち、毎回左上を原点に戻す。X にシーン上の移動量を −1280〜1280 px で指定する。負なら左、正なら右に動く。省略時は不透明な部分を切り抜いて左半分に収め、約1秒後に右半分へ移す。
- `--wait-end` に各回の自然終了を待つ上限秒数を指定する。実行中の表示を検出してから実時間で測る。終了しない場合、予定した移動や音の操作より早く終了した場合、映像入力の移動前後の撮影が揃わない場合に試験が失敗する。
- `--capture-interval` で撮影要求の間隔を秒単位で指定する。既定値は0.5秒。実行中の検出直後に描画前の画面を撮らないよう、最初の撮影まで指定間隔と0.5秒の短い方だけ待つ。移動がある場合、最初の待ち時間を移動時刻の半分以内に収める。前の画像の保存中に撮影を重ねない。実際の間隔が延びても、移動を撮影待ちにしない。`--move` と `--capture-interval` の指定には `--wait-end` が必要になる。

`act-test/runs.json` の各回の操作時刻と画像を順に追う。初回に頭で受けた直後の加点と上昇、左に動いて外した後の得点維持と終了表示を確認する。再開直後の0点と、右に動いて次の球も受けたときの加点を確認する。作品の落下位置や速度に合わせて移動量と時刻を調整する。終了表示を描く前に停止した場合、画像から勝敗を判断できない。

## 保存した画像を一覧で見る

試験の終了後に、次のコマンドで画像一覧を作る。OBS を再起動せずに、既存の `runs.json` と `frames` を使える。

```powershell
.venv\Scripts\python.exe tests/gallery.py D:\Probe\volley\act-test\runs.json
```

出力先の `act-test/gallery.html` をブラウザで開く。初回 → 再開後の順に、各回の撮影要求と操作を記録順に表示する。画像を選ぶと元の PNG が開く。ファイル名に含まれる時刻が同じでも、画像の番号で区別できる。

- 秒数は実行中の検出からの経過時間を示す。撮影要求と描画には時間差があるため、操作の前後で複数の画像を見比べる。
- 最後の画像が黒い場合も直前の終了表示を確認する。次に再開直後の得点を調べる。得点や勝敗の判定は制作者が行う。
- 画像一覧を移動するときは `frames` と一緒にフォルダーごと移す。既存の `gallery.html` を残して再生成するには、先に別名で保存して元の出力先を空ける。
- 記録にある PNG が見つからない場合や、画像を読み取れない場合、該当するファイル名を表示して生成を中止する。記録にない画像を一覧に加えない。

## 音声入力と反応を区別する例

次のファイルをゲームパッケージの直下に入れ、上の2通りの指定で比較する。左右の中央に不透明な部分がくるよう、中央が不透明な円形の PNG を使う。`RECEIVED` は音声ブロックを1回以上受けた状態を表す。`ACTION` はピークが0を超えたときにゲームが起こす反応である。ミュート中に `RECEIVED` と `WAIT` が同時に出る場合もある。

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

既定では試験スクリプトが「ゲーム開始」(`start`) と「ゲーム停止」(`stop`) を順に操作する。`run=1` が初回、`run=2` が再開後の記録である。ゲームが自ら終了した場合は `natural-end` と記録する。

`tests/local.py` は起動する専用 OBS にだけ `ACT_AUDIO_DIAGNOSTICS=1` を渡す。ログの読み方は [音声入力の診断](../reference/api2.md#制作時の音声入力の診断) を参照する。上の例で未割り当てなら `unassigned`、ミュート中の無音を受信すると `silent`、解除後に音量が上がると `signal` が出る。v0.3.0 の本体を使うと音声入力の診断が出ない。

専用 OBS の `act-test/frames` にある画像と `config/obs-studio/logs` のログを参照する。`act-test/inputs.json` に入力 ID と割り当て先を記録する。ログの `ACT local` で実行番号と操作を追い、各撮影要求に続く `ACT captured` で画像を特定する。既定の撮影では各回の開始から約0.5秒後と、移動から0.5秒以上経過した時点で撮影する。上の音声比較例では両条件とも約2.5秒後に2枚目を撮る。開始直後の基準値 0 は本体の開始処理に基づく。終了時の実測値は各回の `Broadcasteract session status=0 updates=...` から取得する。

CLI の標準出力は UTF-8 で読み取る。正常終了時に `act-test/runs.json` に実行番号、更新数、終了理由、操作と撮影要求の実時間、保存画像への相対パスを記録する。`before` と `after` は移動前後の撮影要求を指す。映像入力のない連続撮影では全画像を `before` と記録する。要求直後の画面に移動が反映されていない場合、次の画像も調べる。得点や勝敗を自動判定しない。

終了コード 0 は、両方の実行で更新数が増え、操作前後の画像を復号し、停止と OBS の正常終了を確認したことを示す。操作完了前の自然終了では未完了の操作を報告する。音源の操作記録だけでは、音声入力の受信とゲームの反応を確定できない。[音量の表示例](../tutorial/api2.md#マイクの音量を表示する) で `available` と音量を確認し、得点や表示の変化を別に比較する。画面から判別できない項目は未確認とする。

動作確認を終えたら、[ゲームパッケージと配布ページを用意します](distribute.md)。
