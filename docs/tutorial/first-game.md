# 画面に経過時間を表示しよう

空のフォルダーに次の2ファイルをUTF-8で保存します。映像入力を使わずにゲーム更新を試せます。

## マニフェスト `manifest.json`

```json
{"name":"Timer","version":"1.0","author":"Example","apiVersion":1,"width":1920,"height":1080,"inputs":{}}
```

## main.js

```js
let ticks = 0;
function start() { ticks = 0; }
function update(dt) {
  draw.text(String(Math.floor(ticks / 30)), 100, 100, 64);
  ticks++;
}
function stop() {}
```

2 ファイルをまとめてゲームZIPを作ります。ゲームZIPの直下に両方のファイルを置きます。OBS にゲームソース「Broadcasteract」を追加し、プロパティの「ゲームZIP」で作成したファイルを選びます。「ゲーム開始」を押すと左上の数字が 0 から増えます。「ゲーム停止」の後に「ゲーム開始」を押すと 0 に戻ります。

ゲーム内時間はゲーム更新 1 回につき 1/30 秒進みます。通常、OBS の出力が 30 fps なら毎フレーム、60 fps なら 2 フレームごとに更新します。見送った更新を補わないため、負荷が高いと数字の進みが実時間より遅れます。

次に[API参照](../reference/game.md)の例で映像入力を宣言し、入力 ID を `player` にします。`start` で `input("player")` を呼び出します。`bounds()`を読むのは`update`の中です。判定には320×180の格子を使うため、細い輪郭や小さな穴を捉えられない場合があります。

## 映像の中央を調べる

`manifest.json`の`"inputs":{}`を`"inputs":{"player":{"type":"video"}}`に変更します。`main.js`を次の内容に置き換えます。

```js
let player;
function start() {
  player = input("player");
}
function update(dt) {
  const b = player.bounds();
  const alpha = player.alphaAt(b.x + b.width / 2, b.y + b.height / 2);
  draw.text(alpha >= 0.5 ? "HIT" : "MISS", 100, 100, 64);
}
function stop() {}
```

新しいゲームZIPを作り、ゲームソースのプロパティの「ゲームZIP」で選びます。「映像入力 player」で背景が透明なアバターのシーンを入力ソースに指定し、「ゲーム開始」を押します。入力映像の中央の不透明度が 50% 以上なら `HIT`、50% 未満なら `MISS` と表示されます。
