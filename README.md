# Broadcasteract

[![a11v lab](https://a11v.dev/badge.svg)](https://a11v.dev/broadcasteract)

Make your broadcast interactive.

![An avatar dodges the target in Dodge It! / Dodge It! でアバターが照準を避ける様子](assets/broadcasteract-01.gif)

[English](#english) · [日本語](#日本語)

Also listed on [Plugin Soko-kun](https://soko-kun.a11v.dev/plugins/allegromoltov/broadcasteract?lang=en). / [配信プラグイン倉庫くん](https://soko-kun.a11v.dev/plugins/allegromoltov/broadcasteract) にも掲載しています。

## English

Broadcasteract is a free plugin that turns OBS Studio into an interactive, real-time game engine.

This experiment uses OBS Studio’s built-in video compositing and audio processing to build a game engine with minimal additional code.

Write game logic in JavaScript and choose an OBS video source or scene as the input source. Add the game source to your usual scene to stream or record the game's visuals and sound effects.

[Create a game](docs/tutorial/first-game.md) · [Play the sample game](docs/how-to/play.md) · [JavaScript API](docs/reference/game.md)

### Build a game that responds to video

With a transparent background, you can use the outline of an avatar or a person on a webcam for collision detection. This example displays `HIT` when opacity at the center of the input video reaches 50% or more.

```js
let player;

function start() {
  player = input("player");
}

function update(dt) {
  const b = player.bounds();
  const x = b.x + b.width / 2;
  const y = b.y + b.height / 2;

  if (player.alphaAt(x, y) >= 0.5) {
    draw.text("HIT", 100, 100, 64);
  }
}

function stop() {}
```

The game creator defines `player` as the input ID. The broadcaster selects an input source under `Video input player` in OBS. Each broadcaster can use a different source without changing the game code.

### Share a game

Define the game name and inputs in the manifest, `manifest.json`, and write the game logic in `main.js`. Package both files with your images and sound effects in a game ZIP. Broadcasters can switch games by selecting a file under `Game ZIP` in OBS.

### Sample game — Dodge It!

In Dodge It!, move your body on camera or move your avatar to dodge the target.

[Watch Dodge It! gameplay on YouTube](https://youtu.be/xjeEChTD8cA)

When the target appears, lean in the direction of the arrow and hold that position until the large ring finishes shrinking. About one second after the third warning beep, you score a point if opacity at the center of the target is below 50%.

### Sample game — Balance It!

Move left and right to balance stacks of soba baskets on a tray above your head. Start with three tiers in a shopping street at dusk and aim for 48.

[Watch Balance It! gameplay on YouTube](https://youtu.be/cfFiY2ynjLI)

Stay centered for the first two seconds. Guide the top basket under the yellow marker and slow down before the next basket lands. The noodles below disappear on contact. The tier count increases once the new basket settles.

### Play with your avatar

Choose the plugin ZIP and one game ZIP. The links below are for v0.2.1 once published. [All published releases](https://github.com/AllegroMoltoV/broadcasteract/releases)

[Download the plugin ZIP for Windows x64](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/broadcasteract-windows-x64.zip) · [Download the Dodge It! game ZIP](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/Dodge-It.zip) · [Download the Balance It! game ZIP](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/Balance-It.zip)

<details>
<summary>Verify the downloaded ZIP files (optional)</summary>

Use GitHub CLI to verify each downloaded file against tag `v0.2.1` in this repository. In the download folder, run the command for each ZIP you chose. Stop installation if any check fails.

```powershell
gh attestation verify "broadcasteract-windows-x64.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
gh attestation verify "Dodge-It.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
gh attestation verify "Balance-It.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
```

</details>

1. Close OBS Studio on Windows and extract the Broadcasteract plugin ZIP. Place the `broadcasteract` folder in `C:\ProgramData\obs-studio\plugins`. Keep the selected game ZIP intact.
2. Open OBS Studio. In a scene named Avatar, add only your avatar on a transparent background. For Dodge It!, position the face between 25% and 45% of the way down the frame, excluding the lower edge. For Balance It!, frame the upper body with a little space above the head. Check that the head moves left and right in Avatar.
3. In a separate scene named Play, click `+` in `Sources` and add the `Broadcasteract` game source. Under `Game ZIP`, select `Dodge-It.zip` or `Balance-It.zip`. Fit the game source to the screen. Place any background below Dodge It! in Play. Balance It! draws its own background.
4. Under `Video input player`, choose the Avatar scene as the input source. Selecting the scene preserves the position and scale from step 2.
5. In Play, click `Start game`. Balance It! uses manual display, so the avatar only appears during play. If you see `ALPHA ?`, remove any background, captions or borders from Avatar and enlarge the upper body.

[Avatar setup and troubleshooting](docs/how-to/play.md)

### Game development limits

- Each game can declare one optional video input and, with API version 2, one optional audio input. Select a microphone or media source under `Audio input` in OBS. The game receives volume levels only.
- Game time advances by 1/30 second per game update. Normally, the game updates every frame at 30 fps and every other frame at 60 fps. Skipped updates are never replayed, so game time can fall behind real time under load.
- Opacity is sampled on a 320 × 180 grid. Thin outlines and small holes may go undetected.

[Glossary](docs/reference/term.md) · [Design decisions](docs/README.md)

### Broadcascript and Broadcasteract

| Plugin | How it works |
| --- | --- |
| [Broadcascript](https://github.com/AllegroMoltoV/broadcascript) — Make your broadcast scriptable. | Runs JavaScript in advance to build a timeline, then plays the sequence. |
| Broadcasteract — Make your broadcast interactive. | Calls JavaScript repeatedly during play to update game state in response to live input. |

### License

The plugin, code for both games, original icon, game artwork, and sound effects are available under [GPL-2.0-or-later](LICENSE). Commercial use is allowed. AllegroMoltoV created the Balance It! images and synthesized sounds with the included tools. The Arial Bold font file is not distributed. See the [third-party notices and licenses](THIRD_PARTY_NOTICES.txt). OBS Studio, VRM Actor, and avatars are not included.

You may use the author's gameplay GIF at the top of this page commercially and redistribute it without attribution.

### Release notes

Version 0.2.1 adds Balance It! 1.0.1 as an API version 2 sample for physics, drawing transforms and manual display. Both games also run on plugin version 0.2.0. [API reference](docs/reference/api2.md) · [Examples](docs/tutorial/api2.md)

### Test environment

We tested both games with simulated video input on version 0.2.1 in portable OBS Studio 33.0.3 on Windows 11 x64. For the 0.1 series, we tested gameplay, streaming, and recording with OBS Studio 33.0.3 in portable mode on Windows 11 x64. On Windows Server 2022 x64, we installed OBS Studio 33.0.3 using the official installer and verified plugin installation and gameplay as an administrator.

### Appendix — Portable installation

Place the `broadcasteract` folder in the `plugins` directory next to `portable_mode.txt`.

## 日本語

Broadcasteract は、OBS Studio をインタラクティブなリアルタイムゲームエンジンに変える無料のプラグインです。

OBS が備える映像合成や音声処理の機能を活用し、最小限の追加実装でゲームエンジンを実現する実験的な試みです。

JavaScript でゲームのルールを書き、OBS の映像ソースやシーンを入力ソースに指定できます。ゲームの映像と効果音を出すゲームソースをいつものシーンに追加し、そのまま配信・録画できます。

[ゲームを作る](docs/tutorial/first-game.md) · [サンプルで遊ぶ](docs/how-to/play.md) · [JavaScript API](docs/reference/game.md)

### 映像を使ったゲームを作る

背景を透過したアバターや Web カメラの映像を使うと、人物の輪郭に合わせて当たり判定ができます。たとえば、次のコードは入力映像の中央で不透明度が 50% 以上になると `HIT` を表示します。

```js
let player;

function start() {
  player = input("player");
}

function update(dt) {
  const b = player.bounds();
  const x = b.x + b.width / 2;
  const y = b.y + b.height / 2;

  if (player.alphaAt(x, y) >= 0.5) {
    draw.text("HIT", 100, 100, 64);
  }
}

function stop() {}
```

`player` はゲーム制作者が付けた入力 ID です。配信者が OBS の「映像入力 player」で入力ソースを選びます。ゲームのコードを変えずに、配信者ごとに異なる映像を使えます。

### ゲームを配布する

ゲームの名前と入力をマニフェスト `manifest.json` に、ゲームの動作を `main.js` に記述します。この 2 ファイルを画像や効果音と一緒にゲームZIPにまとめて配布します。配信者は OBS の「ゲームZIP」でファイルを選んでゲームを切り替えられます。

### サンプルゲーム「Dodge It!」

Dodge It! は、映像に映った自分の姿やアバターを動かして照準を避けるゲームです。

[Dodge It! のプレイ動画を YouTube で見る](https://youtu.be/xjeEChTD8cA)

照準が出たら矢印の方向に体を傾け、大きな輪が縮み切るまでその位置を保ちます。3 回目の予告音から約 1 秒後、照準の中心の不透明度が 50% 未満なら 1 点です。

### サンプルゲーム「Balance It!」

夕暮れの商店街で、体を左右に動かして頭上のお盆にそばのせいろを積み上げるゲームです。3段から始めて48段の完走を目指します。

[Balance It! のプレイ動画を YouTube で見る](https://youtu.be/cfFiY2ynjLI)

最初の約2秒間は中央で待ちます。黄色い三角の下に最上段の中央を合わせ、着地前に減速します。新しいせいろが触れると下段のそばが隠れ、安定すると段数が増えます。

### 自分のアバターで遊ぶ

本体ZIPと遊びたいゲームのゲームZIPを選びます。以下のリンクはv0.2.1の公開後に利用できます。[公開済みのリリース一覧](https://github.com/AllegroMoltoV/broadcasteract/releases)

[Windows x64 版の本体ZIPをダウンロード](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/broadcasteract-windows-x64.zip) · [Dodge It! のゲームZIPをダウンロード](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/Dodge-It.zip) · [Balance It! のゲームZIPをダウンロード](https://github.com/AllegroMoltoV/broadcasteract/releases/download/v0.2.1/Balance-It.zip)

<details>
<summary>ダウンロードしたZIPの来歴を確認する（任意）</summary>

GitHub CLIで、ダウンロードしたZIPの作成元をこのリポジトリの`v0.2.1`と照合できます。展開前に保存先のフォルダーで、取得したZIPに対応するコマンドを実行します。検証に失敗した場合は導入を中止してください。

```powershell
gh attestation verify "broadcasteract-windows-x64.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
gh attestation verify "Dodge-It.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
gh attestation verify "Balance-It.zip" --repo AllegroMoltoV/broadcasteract --source-ref refs/tags/v0.2.1
```

</details>

1. Windows 版の OBS Studio を終了し、Broadcasteract の本体ZIPを展開します。中の `broadcasteract` フォルダーを `C:\ProgramData\obs-studio\plugins` に置きます。ゲームZIPは展開せずに保存します。
2. OBS Studioを起動し、「アバター用」シーンに背景が透明なアバターだけを置きます。Dodge It! では画面の上から25%以上45%未満の範囲に顔を合わせます。Balance It! では頭上に少し余白を残し、上半身を大きく映します。「アバター用」で頭が左右に動くことを確認します。
3. 別の「プレイ用」シーンで「ソース」の「＋」からゲームソース「Broadcasteract」を追加します。プロパティの「ゲームZIP」で`Dodge-It.zip`または`Balance-It.zip`を選び、ゲームソースを画面に合わせます。Dodge It! の背景を使う場合は「プレイ用」でゲームソースの下に置きます。Balance It! ではゲームが背景を描きます。
4. 「映像入力 player」で「アバター用」シーンを入力ソースに指定します。シーンを指定すると、手順 2 で調整した位置と大きさが反映されます。
5. 「プレイ用」で「ゲーム開始」を押します。Balance It! は手動表示のため、プレイ中だけアバターが見えます。`ALPHA ?`が出たら「アバター用」から背景や字幕、枠を外し、上半身を大きく映します。

[自分のアバターで遊ぶ手順とトラブルシューティング](docs/how-to/play.md)

### ゲーム制作時の制約

- 映像入力と、API版2で追加した音声入力を各1件まで指定できます。どちらも省略できます。OBSの「音声入力」でマイクやメディアを選ぶと、ゲームに音量だけが渡ります。
- ゲーム内時間はゲーム更新 1 回につき 1/30 秒進みます。通常、OBS の出力が 30 fps なら毎フレーム、60 fps なら 2 フレームごとに更新します。見送った更新を補わないため、高負荷時にゲーム内の時間が実時間より遅れる場合があります。
- 映像の不透明度を 320 × 180 の格子で調べます。細い輪郭や小さな穴を判定できない場合があります。

[用語集](docs/reference/term.md) · [設計判断](docs/README.md)

### Broadcascript と Broadcasteract

| プラグイン | 仕組み |
| --- | --- |
| [Broadcascript](https://github.com/AllegroMoltoV/broadcascript) — Make your broadcast scriptable. | JavaScript を事前に実行してタイムラインを作り、演出を再生します。 |
| Broadcasteract — Make your broadcast interactive. | ゲームの実行中に JavaScript を繰り返し呼び出し、その時点の入力に応じてゲームの状態を更新します。 |

### ライセンス

本体、両ゲームのコード、独自に制作したアイコン、ゲーム画像、効果音を [GPL-2.0-or-later](LICENSE) で提供します。商用利用も可能です。Balance It! の画像と合成音はAllegroMoltoVがリポジトリ内のツールで制作しました。Arial Boldのフォント本体を含みません。[同梱ライブラリの著作権表示とライセンス](THIRD_PARTY_NOTICES.txt)を参照してください。OBS Studio、VRM Actor、アバターは同梱しません。

冒頭のGIFは作者が撮影したプレイ映像です。クレジット表記なしで商用利用・再配布できます。

### 更新情報

0.2.1で物理演算、座標変換、手動表示を使うAPI版2のサンプル「Balance It!」1.0.1を追加しました。本体0.2.0でも両ゲームを遊べます。[APIリファレンス](docs/reference/api2.md) · [最小例](docs/tutorial/api2.md)

### 動作確認環境

Windows 11 x64のポータブル版OBS Studio 33.0.3で本体0.2.1に疑似映像を入力し、両ゲームを検証しました。以下は0.1系の検証結果です。Windows 11 x64 では OBS Studio 33.0.3 をポータブルモードで起動し、ゲームの実行、配信、録画を確認しました。Windows Server 2022 x64 では公式インストーラーで OBS Studio 33.0.3 を導入し、管理者権限でプラグインの導入とゲームの実行を確認しました。

### 補足　ポータブル版の配置先

`portable_mode.txt` と同じ階層の `plugins` に `broadcasteract` フォルダーを置いてください。

---

<img src="https://raw.githubusercontent.com/AllegroMoltoV/a11v-dev/main/site/assets/logo-on-light.svg#gh-light-mode-only" alt="a11v lab" width="120"><img src="https://raw.githubusercontent.com/AllegroMoltoV/a11v-dev/main/site/assets/logo-on-dark.svg#gh-dark-mode-only" alt="a11v lab" width="120">

by [a11v lab](https://a11v.dev/broadcasteract).

a11v lab のロゴは、このリポジトリのライセンスの対象外です。 / The a11v lab logo is not covered by this repository's license.
