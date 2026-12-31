# Broadcasteract の設計資料

Broadcasteract は OBS Studio の映像と音量をゲーム入力に使う独立プラグインである。ゲーム制作者が JavaScript で動作を記述する。配信者がゲームパッケージを選び、映像入力が必要なゲームに入力ソースを割り当てる。

[導入と遊び方](how-to/play.md) · [最初のゲームを作る](tutorial/first-game.md) · [自作のゲームパッケージを専用OBSで試す](how-to/local.md)

[API版3 の物理演算・音声入力・描画変換](reference/api2.md) · [物理・音声・座標変換の最小例](tutorial/api2.md)

[自作ゲームを配布する](how-to/distribute.md) · [配布されたゲームを遊ぶ](how-to/play.md#配布されたゲームを遊ぶ) · [既存ゲームの移行](how-to/play.md#既存ゲームの移行)

## パートと効果音のフェード

[単音でパートと効果音をフェードする](tutorial/music.md#フェードを試す) · [APIと上限](reference/music.md#パートと効果音のフェード)。本体v0.9.0以降が必要。

## v0.8.0の音量調整

[配信者の操作パネル](reference/dock.md) · [ゲーム制作者向け音量API](reference/music.md)

## v0.7.0の画像描画・素材切替・資源診断

[衣装とステージの実習](tutorial/layers.md) · [画像描画と診断の仕様](reference/layers.md)

## v0.6.0の標準MIDI演奏

[単音で演奏を試す](tutorial/music.md) · [演奏API](reference/music.md) · [用語集](reference/term.md)。演奏には本体v0.6.0以降が必要。

## v0.5.0の追加機能

[制作と配布の例](tutorial/extension.md) · [ドック](reference/dock.md) · [保存](reference/storage.md) · [追加コンテンツ](reference/addon.md) · [設計判断](decision/010-extension.md)

## 対応するゲームパッケージ

v1.0.0 で使えるゲームパッケージは API版3 に限る。API 版 1・2 のゲームをそのまま使う場合は本体 v0.2.2 を使用する。ゲーム制作者向けに [移行手順](reference/game.md#api-版-12-からの移行) を示す。

公式 3 作品のうち、Dodge It! で映像入力の自動表示と回避判定、Balance It! で手動表示と物理演算、Spin It! で音量と動きの組み合わせを試せる。

## 参照資料

| 調べる内容 | 文書 |
| --- | --- |
| 日英の表記、入力と配置、時刻の区別 | [用語集](reference/term.md) |
| v1.0.0 で守る動作と品質目標 | [ゲーム更新と描画の保証範囲](reference/runtime.md) |
| 利用場面、対象範囲と合格条件 | [要件と受入条件](reference/requirements.md) |
| ゲームパッケージの構成、座標、JavaScript の呼び出し | [ゲームパッケージと API](reference/game.md) |

## 設計判断

| 判断 | 状態 |
| --- | --- |
| [001 ゲームとプラグインの責務](decision/001-scope.md) | 確定 |
| [002 映像の配置と判定時刻](decision/002-video.md) | 確定 |
| [003 信頼しないゲームの実行境界](decision/003-runtime.md) | 確定 |
| [004 配布物とライセンス](decision/004-distribution.md) | 確定 |
| [005 既存機能の再利用とゲーム更新の出力](decision/005-reuse.md) | 確定 |
| [006 API版3 の実行境界](decision/006-game-api.md) | 確定 |
| [007 公式サンプルの試験と合格条件](decision/007-game-tests.md) | 確定 |
| [008 映像入力の保持と遅れたゲーム更新の扱い](decision/008-response.md) | 確定 |
| [009 ゲーム更新と描画命令の生成を分ける](decision/009-update-render.md) | 確定 |
| [010 配信者の操作と追加コンテンツ](decision/010-extension.md) | 確定 |

確定済みの判断には適用範囲と理由を示す。提案には採用を決める条件を示す。
