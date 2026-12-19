Update the plugin and your game ZIPs together. Broadcasteract v0.3.0 runs only games built for API version 3.

1. Close OBS Studio. Extract `broadcasteract-windows-x64.zip` and install the updated plugin.
2. Download the new `Dodge-It.zip`, `Balance-It.zip` or `Spin-It.zip`. Leave the game ZIP intact.
3. Open OBS Studio and select the new file under `Game ZIP` in the Broadcasteract source properties.

To keep playing API version 1 or 2 games without changing them, use [v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2).

A brief delay in receiving or preparing a valid response at startup or during play no longer ends the session. The game can slow down while waiting for a valid reply. It does not replay missed updates. The three-second timeout still applies.

For game authors, `update(dt)` handles input, game logic and sound in fixed steps of 1/30 second. Move drawing commands to `render()`.

[Setup and gameplay](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.0/README.md#english) · [Migration guide in Japanese](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.0/docs/reference/game.md#旧ゲームzipの移行)

---

本体とゲームZIPを一緒に更新してください。Broadcasteract v0.3.0で使えるゲームZIPはAPI版3のみです。

1. OBS Studioを終了し、`broadcasteract-windows-x64.zip`を展開して本体を更新します。
2. このリリースから`Dodge-It.zip`、`Balance-It.zip`、`Spin-It.zip`のうち、遊びたい作品をダウンロードします。ゲームZIPは展開せずに使います。
3. OBS Studioを開き、Broadcasteractソースのプロパティにある「ゲームZIP」で新しいファイルを選びます。

API版1・2のゲームをそのまま遊ぶ場合は[v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2)をお使いください。

ゲーム開始時やプレイ中に応答が一時的に遅れても、ゲームを続けられるようになりました。有効な応答を待つ間、ゲームの進行が遅れる場合があります。見送った更新の追いつき処理は行いません。応答待ちが3秒に達するとゲームが停止します。

ゲーム制作者は、1回につき1/30秒ずつ進む`update(dt)`に入力の読み取り、ゲームの進行、発音をまとめ、描画命令を`render()`に移してください。

[導入手順と3作品の遊び方](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.0/README.md#日本語) · [移行手順](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.0/docs/reference/game.md#旧ゲームzipの移行)
