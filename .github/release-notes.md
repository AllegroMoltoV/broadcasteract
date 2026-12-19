If you use v0.3.0, close OBS Studio and update only the plugin using `broadcasteract-windows-x64.zip`. Keep your API version 3 game ZIPs. For unmodified API version 1 or 2 games, use [v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2).

### Playing games

- Fixed a startup failure that could occur when multiple OBS instances started games at the same time.
- For games with manual display, the Video input field now explains why the avatar is hidden before play and while stopped. Select the scene containing your avatar to keep its position and scale.

### Creating games

- If `main.js` fails before `start()`, the OBS log now includes the error type and location when available. For example, `detail=eval ReferenceError main.js:1:15` points to line 1, column 15.
- [Test a game ZIP in a dedicated portable OBS setup](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/how-to/local.md). Compare screenshots from two runs and distinguish an unassigned audio input from silence or an audible signal.
- [Troubleshoot startup and drawing errors](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/tutorial/first-game.md#ゲームの実行に失敗したとき) and [estimate memory use for PNG and WAV assets](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/reference/game.md#ゲームzipと素材の容量を見積もる).

[Setup and gameplay](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/README.md#english) · [Migration guide](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/reference/game.md#旧ゲームzipの移行). The developer guides are in Japanese.

---

v0.3.0 をお使いの場合は OBS Studio を終了し、`broadcasteract-windows-x64.zip` で本体だけを更新してください。API版3のゲームZIPを引き続き使えます。API版1・2のゲームをそのまま遊ぶ場合は [v0.2.2](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.2.2) を使用してください。

### ゲームを遊ぶ方へ

- 複数の OBS から同時にゲームを開始すると、一部のゲームが起動しない問題を修正しました。
- 手動表示のゲームで、開始前と停止中にアバターが見えない理由を「映像入力」の下に表示します。調整した位置と倍率を使うには、アバターを配置したシーンを選びます。

### ゲームを作る方へ

- `start()` を呼ぶ前に `main.js` の初期評価で失敗すると、取得できた例外種別と位置を OBS ログに表示します。例えば `detail=eval ReferenceError main.js:1:15` は 1 行目の 15 列目を指します。
- [専用のポータブル版 OBS でゲームZIPを試す](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/how-to/local.md)手順を追加しました。初回と再開後の画面を比較し、音声入力の未割り当て、無音、音量のある状態を区別できます。
- [起動や描画に失敗したときのログの読み方](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/tutorial/first-game.md#ゲームの実行に失敗したとき)と、[PNG と WAV の復号後の容量を見積もる例](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/reference/game.md#ゲームzipと素材の容量を見積もる)を追加しました。

[導入と遊び方](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/README.md#日本語) · [移行手順](https://github.com/AllegroMoltoV/broadcasteract/blob/v0.3.1/docs/reference/game.md#旧ゲームzipの移行)
