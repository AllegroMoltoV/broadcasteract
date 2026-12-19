# 画面に経過時間を表示しよう

空のフォルダーに次の2ファイルをUTF-8で保存します。映像入力を使わずにゲーム更新を試せます。

## マニフェスト `manifest.json`

```json
{"name":"Timer","version":"1.0","author":"Example","apiVersion":3,"width":1920,"height":1080,"inputs":{}}
```

## main.js

```js
let ticks = 0;
function start() { ticks = 0; }
function update(dt) {
  ticks++;
}
function render() {
  draw.text(String(Math.floor(ticks / 30)), 100, 100, 64);
}
function stop() {}
```

2 ファイルをまとめてゲームZIPを作ります。ゲームZIPの直下に両方のファイルを置きます。OBS にゲームソース「Broadcasteract」を追加し、プロパティの「ゲームZIP」で作成したファイルを選びます。「ゲーム開始」を押すと左上の数字が 0 から増えます。「ゲーム停止」の後に「ゲーム開始」を押すと 0 に戻ります。

ゲーム内時間はゲーム更新 1 回につき 1/30 秒進みます。通常、OBS の出力が 30 fps なら毎フレーム、60 fps なら 2 フレームごとに更新します。見送った更新を補わないため、負荷が高いと数字の進みが実時間より遅れます。

次に[API参照](../reference/game.md)の例で映像入力を宣言し、入力 ID を `player` にします。`start` で `input("player")` を呼び出します。`bounds()`を読むのは`update`の中です。判定には320×180の格子を使うため、細い輪郭や小さな穴を捉えられない場合があります。

## 映像の中央を調べる

`manifest.json`の`"inputs":{}`を`"inputs":{"player":{"type":"video"}}`に変更します。`main.js`を次の内容に置き換えます。

```js
let player, alpha;
function start() {
  player = input("player");
}
function update(dt) {
  const b = player.bounds();
  alpha = player.alphaAt(b.x + b.width / 2, b.y + b.height / 2);
}
function render() {
  draw.text(alpha >= 0.5 ? "HIT" : "MISS", 100, 100, 64);
}
function stop() {}
```

新しいゲームZIPを作り、ゲームソースのプロパティの「ゲームZIP」で選びます。「映像入力 player」で背景が透明なアバターのシーンを入力ソースに指定し、「ゲーム開始」を押します。入力映像の中央の不透明度が 50% 以上なら `HIT`、50% 未満なら `MISS` と表示されます。

## 映像が見えないとき

「映像入力 player」にシーンを割り当てたら、ゲームソースのプロパティで状態を確認します。ゲームZIPの再検査中にプレビューが一時的に消える場合があります。「読み込み完了」まで待ちます。

| 表示方式 | 読み込み完了・停止中 | 実行中 |
| --- | --- | --- |
| 自動表示。上の例のまま | 入力映像だけが見える | 入力映像の上に `HIT` または `MISS` が出る |
| 手動表示。`"player":{"type":"video","display":"manual"}` に変更 | 入力映像が見えない | 上のコードでは文字だけが出る |

自動表示で映像が見えない場合は「映像入力 player」の選択と、表示先のシーンでゲームソースの表示・位置を確認します。別のシーンで調整した位置や倍率を使うには、アバター自体を選ばず、そのシーンを選びます。

手動表示で映像も描くには、上の `render()` の `draw.text()` の前に `draw.video("player", 0, 0, 1920, 1080);` を入れます。文字だけが見える場合は描画先の座標と重なり順を調べます。`start()` で入力の参照を保存し、`update(dt)` で不透明度を読む部分はそのまま使えます。

## ゲームの実行に失敗したとき

「ゲームの実行に失敗したため、ゲームを停止しました。」と出たら、OBS の「ヘルプ」→「ログファイル」→「現在のログを表示」を開きます。失敗した時刻の `Broadcasteract` の行で `operation` と `detail` を組み合わせて読みます。

| `operation` | `detail` の先頭 | 最初に調べる箇所 |
| --- | --- | --- |
| `start` | `eval` | `main.js` の構文と関数の外で実行する式。`SyntaxError main.js:1:15` なら 1 行目の 15 列目付近の構文、`ReferenceError` なら変数名と宣言位置 |
| `start` | `start` | `start()` の初期化処理と、上の 4 関数の定義 |
| `update` | `draw` | `draw.video()` の入力 ID と手動表示の指定、座標変換の保存と復帰 |
| `update` | `update` | `update(dt)` 内の描画命令を `render()` に移します。両関数の例外や引数も確認します |

[API の上限とトラブルシューティング](../reference/api2.md#上限とトラブルシューティング)も参照してください。

## 変更を試す

`main.js` の表示を `HIT` から `TOUCH` に書き換え、同じ場所に同じ名前でゲームZIPを作り直します。保存が終わったら、ゲームソースのプロパティで「再読み込み」を押します。実行中のゲームは最初から始まります。停止中なら「ゲーム開始」を押します。入力映像の中央にアバターを移し、表示が `TOUCH` に変わることを確認します。

結果画面を見せる場合は、表示したい時間だけ更新と描画を続け、その後の更新で `game.end()` を呼びます。終了を要求した更新で `render()` を呼び出さず、停止後にゲームの描画を消します。
