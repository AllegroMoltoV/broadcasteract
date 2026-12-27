# API版3を試す

次のマニフェストを `manifest.json` として保存します。例ごとに1つのコードブロックを `main.js` に保存し、[最初のゲーム](first-game.md)と同じ手順でゲームパッケージの直下に入れます。ゲームごとに必要な入力だけを宣言してください。[引数・上限とトラブルシューティング](../reference/api2.md)も参照してください。

```json
{"name":"Example","version":"1","author":"AllegroMoltoV","apiVersion":3,"width":1280,"height":720}
```

## ボールを床で跳ね返す

入力と素材は不要です。落下するボールと床の位置を文字で示します。接触開始の更新で星印に変わります。

```js
let ball, hit, x, y;
function start() {
  physics.createWorld();
  physics.createBody({type:"static", x:640, y:610, width:900, height:20});
  ball = physics.createBody({x:640, y:80, radius:20, restitution:0.9});
}
function update() {
  hit = physics.step().length > 0;
  ({x,y} = physics.state(ball));
}
function render() {
  draw.text(hit ? "*" : "O", x-16, y-24, 36);
  draw.text("============", 500, 600, 36);
}
function stop() {}
```

## 映像の輪郭に台を追従させる

マニフェストの末尾の `}` の直前に `,"inputs":{"player":{"type":"video"}}` を追加します。「映像入力 player」に透明な背景の映像を選びます。中央の走査線で最初に見つけた不透明な点を目標にします。速度の上限で、入力の飛びによる急加速を抑えます。

```js
let player, platform, left;
function start() {
  player = input("player");
  physics.createWorld();
  platform = physics.createBody({type:"kinematic", x:640, y:500, width:140, height:20});
}
function update(dt) {
  const x = physics.state(platform).x;
  let target = x;
  for (let i=0; i<game.width; i+=4) {
    if (player.alphaAt(i, 360) >= 0.5) { target = i; break; }
  }
  physics.setVelocity(platform, Math.max(-600, Math.min(600, (target-x)/dt)), 0);
  physics.step();
  left = physics.state(platform).x - 70;
}
function render() {
  draw.text("======", left, 490, 32);
}
function stop() {}
```

## マイクの音量を表示する

マニフェストの末尾の `}` の直前に `,"inputs":{"mic":{"type":"audio"}}` を追加します。「音声入力 mic」でマイクを選びます。音源を選ぶだけで配信にマイクの音が加わることはありません。既存のミキサー設定が適用されます。

```js
let mic, level;
function start() { mic = input("mic"); }
function update() {
  level = mic.levels();
}
function render() {
  const {available, rms, peak} = level;
  const db = rms > 0 ? (20*Math.log10(rms)).toFixed(1) : "-inf";
  draw.text(available ? db+" dBFS / peak "+peak.toFixed(3) : "No input", 20, 20, 36);
}
function stop() {}
```

発声の検出には、最初に静かな状態と普段の発声のRMSを測り、両者の間に閾値を置きます。開始の閾値を超えた瞬間だけ動作させ、低い解除閾値を下回るまで再検出を待ちます。未受信の区間を無音として学習に使わないでください。

## 画像の中心で回す

例として160 × 80ピクセルのPNGを `images/mark.png` としてゲームパッケージに入れます。この画像の復号後の容量は160 × 80 × 4 = 51,200バイトです。別の画像を使う場合は、PNGとWAVを合わせた復号後の容量を[素材の上限](../reference/game.md#実行時の上限値)の32 MiB以内に収めてください。中心を原点に移してから、左上を半幅・半高だけ戻して描きます。

```js
let angle;
function start() { angle=0; }
function update(dt) {
  angle = (angle + dt) % (2*Math.PI);
}
function render() {
  draw.save();
  draw.translate(640,360);
  draw.rotate(angle);
  draw.image("mark.png",-80,-40,160,80);
  draw.restore();
}
function stop() {}
```

## 2枚の画像をまとめて回し、表示を固定する

同じく `images/mark.png` を用意します。画面中央を軸に両方を回転・縮小し、最後に画面座標で文字を重ねます。

```js
let angle;
function start() { angle=0; }
function update(dt) {
  angle = (angle + dt) % (2*Math.PI);
}
function render() {
  draw.save();
  draw.translate(640,360);
  draw.rotate(angle);
  draw.scale(0.75,0.75);
  draw.translate(-640,-360);
  draw.image("mark.png",400,320,80,80);
  draw.image("mark.png",800,320,80,80);
  draw.restore();
  draw.text("HUD",20,20,32);
}
function stop() {}
```
