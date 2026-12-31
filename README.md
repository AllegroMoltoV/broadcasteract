# Broadcasteract

[![a11v lab](https://a11v.dev/badge.svg)](https://a11v.dev/broadcasteract)

Broadcasteract 1.0.0 is the first stable release of this free OBS Studio plugin. Play with your voice and avatar, then stream or record the game directly in OBS. Create games in JavaScript and share each game as a single `.bactgame` file.

[Play](#play-with-your-avatar) · [Create](docs/tutorial/first-game.md) · [Distribute](docs/how-to/distribute.md) · [1.x compatibility](docs/reference/game.md#1xの互換方針)

OBS Studio用の無料プラグイン「Broadcasteract」正式版1.0.0の提供を開始しました。声やアバターの動きでゲームを遊び、そのままOBSで配信・録画できます。制作者はJavaScriptでゲームを作り、`.bactgame`ファイル1つにまとめて配布できます。

[遊ぶ](docs/how-to/play.md) · [作る](docs/tutorial/first-game.md) · [配布する](docs/how-to/distribute.md) · [1.xの互換方針](docs/reference/game.md#1xの互換方針)

## Made with Broadcasteract

### Echo Updraft

![Echo Updraft](https://raw.githubusercontent.com/AllegroMoltoV/broadcasteract/main/assets/echo-updraft.jpg)

Lean left or right to aim and use your voice to jump. Guide a little robot to the summit at 3,776 meters in this climbing game built with Broadcasteract.

[Watch the Echo Updraft trailer on YouTube](https://youtu.be/aEXZqZYkH44) · [Download for free on BOOTH](https://allegromoltov.booth.pm/items/9577488)

あなたが傾くとロボットも傾く！<br>
声を出すとジャンプ！

『Echo Updraft』は、Broadcasteractで制作した登山アクションゲームです。体を左右に傾けてジャンプの方向を決め、声の大きさで跳ぶ高さを調整します。小さなロボットを標高3,776mの頂上まで導きましょう。

[YouTubeで『Echo Updraft』のPVを見る](https://youtu.be/aEXZqZYkH44) · [BOOTHで無料ダウンロード](https://allegromoltov.booth.pm/items/9577488)

[English](#english) · [日本語](#日本語)

Also listed on [Plugin Soko-kun](https://soko-kun.a11v.dev/plugins/allegromoltov/broadcasteract?lang=en). / [配信プラグイン倉庫くん](https://soko-kun.a11v.dev/plugins/allegromoltov/broadcasteract) にも掲載しています。

## English

Broadcasteract 1.x supports existing API version 3 games and compatible add-ons. To keep your saves, retain the game path and game ID. Close OBS, move the old plugin folder outside the plugin search path and install the whole folder from the new ZIP so the plugin and worker match.

[Illustrated setup guide in Japanese](docs/how-to/play.md) · [JavaScript API](docs/reference/game.md)

### Build a game that responds to video

With a transparent background, you can use the outline of an avatar or a person on a webcam for collision detection. This example displays `HIT` when opacity at the center of the input video reaches 50% or more.

```js
let player, hit;

function start() {
  player = input("player");
}

function update(dt) {
  const b = player.bounds();
  const x = b.x + b.width / 2;
  const y = b.y + b.height / 2;

  hit = player.alphaAt(x, y) >= 0.5;
}

function render() {
  if (hit) {
    draw.text("HIT", 100, 100, 64);
  }
}

function stop() {}
```

The game creator defines `player` as the input ID. The broadcaster selects an input source under `Video input player` in OBS. Each broadcaster can use a different source without changing the game code.

### Share a game

Create a ZIP archive with `manifest.json` and `main.js` at the root. Include any images and sound effects, then change the extension from `.zip` to `.bactgame`. [Test your game](docs/how-to/local.md) · [Prepare a download and instructions](docs/how-to/distribute.md)

### Sample game — Dodge It!

In Dodge It!, move your body on camera or move your avatar to dodge the target.

![An avatar dodges the target in Dodge It!](assets/broadcasteract-01.gif)

[Watch Dodge It! gameplay on YouTube](https://youtu.be/xjeEChTD8cA)

When the target appears, lean in the direction of the arrow and hold that position until the large ring finishes shrinking. About one second after the third warning beep, you score a point if opacity at the center of the target is below 50%.

### Sample game — Balance It!

Move left and right to balance stacks of soba baskets on a tray above your head. Start with three tiers in a shopping street at dusk and aim for 48.

![An avatar balances soba baskets on a tray in Balance It!](assets/balance-it-01.gif)

[Watch Balance It! gameplay on YouTube](https://youtu.be/cfFiY2ynjLI)

Stay centered for the first two seconds. Guide the top basket under the yellow marker and slow down before the next basket lands. The noodles below disappear on contact. The tier count increases once the new basket settles.

### Sample game — Spin It!

Lean left or right to steer. Make a short sound to spin through monsters and score one point per hit. A steel wall ends your run even during a spin.

![A spin attack followed by a collision with a steel wall in Spin It!](assets/spin-it-01.gif)

[Watch another Spin It! run on YouTube](https://youtu.be/X3uO0s-NcbM)

Stay centered for the first three monsters. When a yellow ring appears around the lead monster, wait a moment, then make a short sound. The spin lasts 0.8 seconds. Dodge monsters while `CHARGING` is displayed. Once `SPIN READY` returns, you can spin again.

When `DODGE` appears, lean left or right. Keep the yellow triangle outside the black and yellow striped band as you pass the wall.

### Play with your avatar

Download [Broadcasteract for Windows x64](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/broadcasteract-windows-x64.zip) and choose a game to play.

#### Echo Updraft

[Download Echo Updraft on BOOTH](https://allegromoltov.booth.pm/items/9577488)

Extract the ZIP and follow the [illustrated setup guide in Japanese](docs/how-to/play.md) to load `Echo-Updraft.bactgame` in OBS. The download includes a game manual and terms of use in Japanese.

#### Official sample games

- [Dodge It! game package](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Dodge-It.bactgame)
- [Balance It! game package](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Balance-It.bactgame)
- [Spin It! game package](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Spin-It.bactgame)

[Browse published releases](https://github.com/AllegroMoltoV/broadcasteract/releases)

<details>
<summary>Verify the plugin and official samples from GitHub (optional)</summary>

Use GitHub CLI to verify each downloaded file against tag `v1.0.0` in this repository. In the download folder, run the command for each file you chose. Stop installation if any check fails.

```powershell
gh attestation verify "broadcasteract-windows-x64.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Dodge-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Balance-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Spin-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
```

</details>

1. Close OBS Studio on Windows and extract the Broadcasteract plugin ZIP. Place the `broadcasteract` folder in `C:\ProgramData\obs-studio\plugins`. Keep the selected game package intact.
2. Open OBS Studio. In a scene named Avatar, add only your avatar on a transparent background. For Dodge It!, position the face between 25% and 45% of the way down the frame, excluding the lower edge. For Balance It! and Spin It!, frame the upper body with a little space above the head. Check that the head moves left and right in Avatar.
3. In a separate scene named Play, click `+` in `Sources` and add the `Broadcasteract` game source. Under `Game Package`, select `Dodge-It.bactgame`, `Balance-It.bactgame` or `Spin-It.bactgame`. Fit the game source to the screen. Place any background below Dodge It! in Play. Balance It! and Spin It! draw their own backgrounds.
4. Under `Video input player`, choose the Avatar scene as the input source. Selecting the scene preserves the position and scale from step 2.
5. For Spin It!, choose your existing OBS microphone source under `Audio input mic`. The microphone setting in VRM Actor controls lip tracking. The game uses the volume of the OBS source.
6. Close Properties. In OBS, open Docks → Broadcasteract, select the game source in Play and click `Start game`. Balance It! and Spin It! use manual display, so the avatar appears only during play. In Spin It!, check the framing in `PILOT CAM`. If you see `ALPHA ?` or `CHECK AVATAR`, remove any background, captions or borders from Avatar and enlarge the upper body.
7. On the Spin It! title screen, face forward and stay quiet for about 1.3 seconds during `HOLD STILL`. When `SAY “AH”` appears, say “ah” at your usual volume, then pause. Flight starts automatically after calibration.

Use `Music volume` and `Sound effects volume` in the [dock](docs/reference/dock.md) during play. OBS saves both levels separately for each game source.

[Avatar setup and troubleshooting](docs/how-to/play.md)

### Game development limits

- Each game can declare one optional video input and one optional audio input. Select a microphone or media source under `Audio input` in OBS. The game receives volume levels only. If a declared audio input is unassigned, the dock and Properties show a reminder. You can still start and play.
- Game time advances by 1/30 second per game update. Normally, the game updates every frame at 30 fps and every other frame at 60 fps. Skipped updates are never replayed, so game time can fall behind real time under load.
- Opacity is sampled on a 320 × 180 grid. Thin outlines and small holes may go undetected.

To play Standard MIDI Files, see the [music tutorial](docs/tutorial/music.md) and [music API](docs/reference/music.md). The plugin ZIP includes a working example.

The [costume and stage tutorial](docs/tutorial/layers.md) covers sprite regions, tinting, opacity, asset switching, and JSON resource diagnostics during gameplay. The plugin ZIP includes the development tools.

[Glossary](docs/reference/term.md) · [Design decisions](docs/README.md)

### Broadcascript and Broadcasteract

| Plugin | How it works |
| --- | --- |
| [Broadcascript](https://github.com/AllegroMoltoV/broadcascript) — Make your broadcast scriptable. | Runs JavaScript in advance to build a timeline, then plays the sequence. |
| Broadcasteract — Make your broadcast interactive. | Calls JavaScript repeatedly during play to update game state in response to live input. |

### License

Echo Updraft is distributed separately under its own terms of use. See the terms included in the [BOOTH download](https://allegromoltov.booth.pm/items/9577488). The license for the plugin and samples does not cover the Echo Updraft artwork above.

The plugin, original icon, and the code, artwork and sound effects for all three sample games are available under [GPL-2.0-or-later](LICENSE). Commercial use is allowed. AllegroMoltoV created the images and synthesized sounds for Balance It! and Spin It! with the included tools. The artwork uses Arial Bold for Balance It! and DejaVu Sans Bold and Bold Oblique for Spin It! We do not distribute the font files. See the [third-party notices and licenses](THIRD_PARTY_NOTICES.txt). OBS Studio, VRM Actor, and avatars are not included.

You may use the gameplay GIFs on this page commercially and redistribute them without attribution.

### Release notes

Starting with v0.4.0, select a `.bactgame` file in OBS. For an API version 3 game ZIP, keep the original, change the copy's extension from `.zip` to `.bactgame` and select it again in the existing source. [Migration instructions](docs/how-to/play.md#既存ゲームの移行) · [v0.3.2 downloads](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.3.2)

For unmodified API version 1 or 2 games, use [v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2).

[Testing your own game](docs/how-to/local.md) · [Troubleshooting startup errors](docs/tutorial/first-game.md#ゲームの実行に失敗したとき) · [Estimating asset sizes](docs/reference/game.md#ゲームパッケージと素材の容量を見積もる) · [Migration guide for API versions 1 and 2](docs/reference/game.md#api-版-12-からの移行)

### Test environment

Windows 11 x64 with OBS Studio 33.0.3.

### Appendix — Portable installation

Place the `broadcasteract` folder in the `plugins` directory next to `portable_mode.txt`.

## 日本語

[遊ぶ](docs/how-to/play.md) · [作る](docs/tutorial/first-game.md) · [配布する](docs/how-to/distribute.md) · [1.xの互換方針](docs/reference/game.md#1xの互換方針)

Broadcasteract 1.xではAPI版3の既存ゲームと対応する追加パッケージを使えます。記録を引き継ぐには、本編の保存場所・ファイル名とゲームIDを維持してください。更新時はOBSを終了し、旧版フォルダーをプラグインの検索先から退避します。本体とワーカーの版をそろえるため、新しいZIPのフォルダーを丸ごと配置してください。

[JavaScript API](docs/reference/game.md)

### 映像を使ったゲームを作る

背景を透過したアバターや Web カメラの映像を使うと、人物の輪郭に合わせて当たり判定ができます。たとえば、次のコードは入力映像の中央で不透明度が 50% 以上になると `HIT` を表示します。

```js
let player, hit;

function start() {
  player = input("player");
}

function update(dt) {
  const b = player.bounds();
  const x = b.x + b.width / 2;
  const y = b.y + b.height / 2;

  hit = player.alphaAt(x, y) >= 0.5;
}

function render() {
  if (hit) {
    draw.text("HIT", 100, 100, 64);
  }
}

function stop() {}
```

`player` はゲーム制作者が付けた入力 ID です。配信者が OBS の「映像入力 player」で入力ソースを選びます。ゲームのコードを変えずに、配信者ごとに異なる映像を使えます。

### ゲームを配布する

`manifest.json` と `main.js` が直下に来るように、使用する画像や効果音と一緒に ZIP にまとめます。拡張子を `.zip` から `.bactgame` に変更します。[自作ゲームを試す](docs/how-to/local.md) · [配布物と案内文を用意する](docs/how-to/distribute.md)

### サンプルゲーム「Dodge It!」

Dodge It! は、映像に映った自分の姿やアバターを動かして照準を避けるゲームです。

![Dodge It! でアバターが照準を避ける様子](assets/broadcasteract-01.gif)

[Dodge It! のプレイ動画を YouTube で見る](https://youtu.be/xjeEChTD8cA)

照準が出たら矢印の方向に体を傾け、大きな輪が縮み切るまでその位置を保ちます。3 回目の予告音から約 1 秒後、照準の中心の不透明度が 50% 未満なら 1 点です。

### サンプルゲーム「Balance It!」

夕暮れの商店街で、体を左右に動かして頭上のお盆にそばのせいろを積み上げるゲームです。3段から始めて48段の完走を目指します。

![Balance It! で頭上のお盆にそばのせいろを積む様子](assets/balance-it-01.gif)

[Balance It! のプレイ動画を YouTube で見る](https://youtu.be/cfFiY2ynjLI)

最初の約2秒間は中央で待ちます。黄色い三角の下に最上段の中央を合わせ、着地前に減速します。新しいせいろが触れると下段のそばが隠れ、安定すると段数が増えます。

### サンプルゲーム「Spin It!」

体を左右に傾けて操縦し、短く声を出して回転攻撃でモンスターを倒します。1体につき1点です。鉄の壁にぶつかると回転中でもゲームが終了します。

![Spin It! で回転攻撃を繰り出した後、鉄の壁に衝突する様子](assets/spin-it-01.gif)

[Spin It! の別のプレイを YouTube で見る](https://youtu.be/X3uO0s-NcbM)

最初の3体は中央で狙います。先頭のモンスターに黄色い輪が出たら、少し待ってから短く声を出します。回転は0.8秒間続きます。`CHARGING`の間はモンスターを避け、`SPIN READY`に戻ったら再び回転できます。

`DODGE`が出たら体を左右に傾けます。壁を通過するときに、画面下の計器の黄色い三角が黄黒の帯の外に出るようにします。

### 自分のアバターで遊ぶ

[Windows x64版のBroadcasteract](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/broadcasteract-windows-x64.zip)と、遊びたいゲームをダウンロードしてください。

#### Echo Updraft

[BOOTHで『Echo Updraft』をダウンロード](https://allegromoltov.booth.pm/items/9577488)

ZIPを展開し、[画像付きの導入手順](docs/how-to/play.md)に沿ってOBSで`Echo-Updraft.bactgame`を読み込んでください。遊び方と利用規約を同梱しています。

#### 公式サンプルゲーム

- [Dodge It! のゲームパッケージ](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Dodge-It.bactgame)
- [Balance It! のゲームパッケージ](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Balance-It.bactgame)
- [Spin It! のゲームパッケージ](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v1.0.0/Spin-It.bactgame)

[公開済みのリリース一覧](https://github.com/AllegroMoltoV/broadcasteract/releases)

<details>
<summary>GitHubから取得した本体と公式サンプルの来歴を確認する（任意）</summary>

GitHub CLIで、ダウンロードしたファイルの作成元をこのリポジトリの`v1.0.0`と照合できます。展開前に保存先のフォルダーで、取得したファイルに対応するコマンドを実行します。検証に失敗した場合は導入を中止してください。

```powershell
gh attestation verify "broadcasteract-windows-x64.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Dodge-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Balance-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
gh attestation verify "Spin-It.bactgame" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v1.0.0
```

</details>

1. Windows 版の OBS Studio を終了し、Broadcasteract の本体ZIPを展開します。中の `broadcasteract` フォルダーを `C:\ProgramData\obs-studio\plugins` に置きます。ゲームパッケージは展開せずに保存します。
2. OBS Studioを起動し、「アバター用」シーンに背景が透明なアバターだけを置きます。Dodge It! では画面の上から25%以上45%未満の範囲に顔を合わせます。Balance It! と Spin It! では頭上に少し余白を残し、上半身を大きく映します。「アバター用」で頭が左右に動くことを確認します。
3. 別の「プレイ用」シーンで「ソース」の「＋」からゲームソース「Broadcasteract」を追加します。プロパティの「ゲームパッケージ」で`Dodge-It.bactgame`、`Balance-It.bactgame`、`Spin-It.bactgame`のいずれかを選び、ゲームソースを画面に合わせます。Dodge It! の背景を使う場合は「プレイ用」でゲームソースの下に置きます。Balance It! と Spin It! ではゲームが背景を描きます。
4. 「映像入力 player」で「アバター用」シーンを入力ソースに指定します。シーンを指定すると、手順 2 で調整した位置と大きさが反映されます。
5. Spin It! では「音声入力 mic」でOBSで使用中のマイク音源を選びます。VRM Actorのマイク設定は口の追跡用です。ゲームはOBSの音源の音量を使います。
6. プロパティを閉じ、OBSの「ドック」→「Broadcasteract」で「プレイ用」のゲームソースを選び、「ゲーム開始」を押します。Balance It! と Spin It! は手動表示のため、プレイ中だけアバターが見えます。Spin It! では`PILOT CAM`で構図を確認します。`ALPHA ?`や`CHECK AVATAR`が出たら「アバター用」から背景や字幕、枠を外し、上半身を大きく映します。
7. Spin It! のタイトル画面で`HOLD STILL`が出ている間は、正面を向いて約1.3秒間静かに待ちます。`SAY “AH”`が出たら普段の声で「あー」と言い、一度声を止めます。音量調整が終わると自動で飛行が始まります。

プレイ中に[操作パネル](docs/reference/dock.md)で「BGM音量」と「SE音量」を調整できます。OBSがゲームソースごとに両方の値を保存します。

[自分のアバターで遊ぶ手順とトラブルシューティング](docs/how-to/play.md)

### ゲーム制作時の制約

- 映像入力と音声入力を各1件まで指定できます。どちらも省略できます。OBSの「音声入力」でマイクやメディアを選ぶと、ゲームに音量だけが渡ります。 ゲームが使う音声入力に音源を選んでいないと、ドックとプロパティに案内が出ます。未割り当てのままでも開始・継続できます。
- ゲーム内時間はゲーム更新 1 回につき 1/30 秒進みます。通常、OBS の出力が 30 fps なら毎フレーム、60 fps なら 2 フレームごとに更新します。見送った更新を補わないため、高負荷時にゲーム内の時間が実時間より遅れる場合があります。
- 映像の不透明度を 320 × 180 の格子で調べます。細い輪郭や小さな穴を判定できない場合があります。

標準MIDIを再生するには、[演奏の実習](docs/tutorial/music.md)と[演奏API](docs/reference/music.md)を参照してください。本体ZIPに完成例を同梱しています。

[衣装とステージの実習](docs/tutorial/layers.md)では、画像の部分描画・着色・不透明度、素材の切替、実行中の資源使用量のJSON取得を試せます。本体ZIPに制作ツールを同梱しています。

[用語集](docs/reference/term.md) · [設計判断](docs/README.md)

### Broadcascript と Broadcasteract

| プラグイン | 仕組み |
| --- | --- |
| [Broadcascript](https://github.com/AllegroMoltoV/broadcascript) — Make your broadcast scriptable. | JavaScript を事前に実行してタイムラインを作り、演出を再生します。 |
| Broadcasteract — Make your broadcast interactive. | ゲームの実行中に JavaScript を繰り返し呼び出し、その時点の入力に応じてゲームの状態を更新します。 |

### ライセンス

『Echo Updraft』には独自の利用規約が適用されます。[BOOTH](https://allegromoltov.booth.pm/items/9577488)で配布するゲームに同梱の利用規約をご覧ください。冒頭の『Echo Updraft』の紹介画像は本体と公式サンプルのライセンスの対象外です。

本体、独自に制作したアイコン、公式サンプル3作のコード・画像・効果音を[GPL-2.0-or-later](LICENSE)で提供します。商用利用も可能です。Balance It! と Spin It! の画像と合成音はAllegroMoltoVがリポジトリ内のツールで制作しました。画像内の文字にはBalance It! でArial Bold、Spin It! でDejaVu Sans BoldとBold Obliqueを使っています。フォント本体を含みません。[同梱ライブラリの著作権表示とライセンス](THIRD_PARTY_NOTICES.txt)を参照してください。OBS Studio、VRM Actor、アバターは同梱しません。

このページのプレイGIFはクレジット表記なしで商用利用・再配布できます。

### 更新情報

v0.4.0 から OBS で選ぶファイルは `.bactgame` です。API 版 3 のゲーム ZIP を使う場合は、原本を残し、コピーの拡張子を `.zip` から `.bactgame` に変更して既存のソースで選び直します。[移行手順](docs/how-to/play.md#既存ゲームの移行) · [v0.3.2 の配布物](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.3.2)

API 版 1・2 のゲームをそのまま遊ぶ場合は [v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2) を使用してください。

[自作ゲームの試験](docs/how-to/local.md) · [ゲーム実行時のトラブルシューティング](docs/tutorial/first-game.md#ゲームの実行に失敗したとき) · [素材の容量の見積もり](docs/reference/game.md#ゲームパッケージと素材の容量を見積もる) · [API版1・2 からの移行手順](docs/reference/game.md#api-版-12-からの移行)

### 動作確認環境

Windows 11 x64とOBS Studio 33.0.3で動作を確認しました。

### 補足　ポータブル版の配置先

`portable_mode.txt` と同じ階層の `plugins` に `broadcasteract` フォルダーを置いてください。

---

<img src="https://raw.githubusercontent.com/AllegroMoltoV/a11v-dev/main/site/assets/logo-on-light.svg#gh-light-mode-only" alt="a11v lab" width="120"><img src="https://raw.githubusercontent.com/AllegroMoltoV/a11v-dev/main/site/assets/logo-on-dark.svg#gh-dark-mode-only" alt="a11v lab" width="120">

by [a11v lab](https://a11v.dev/broadcasteract).

a11v lab のロゴは、このリポジトリのライセンスの対象外です。 / The a11v lab logo is not covered by this repository's license.
