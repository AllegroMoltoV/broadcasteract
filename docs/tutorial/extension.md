# Sky Paths に追加ステージを導入する

[ゲームパッケージ](../reference/term.md)と追加ステージ 2 つを作り、ドックでステージを選択する。Sky Paths では左右に移動する光を中央に合わせて得点を競う。Web カメラやマイクを使わない。

## 制作環境

[Broadcasteract v0.6.0](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.6.0)と[同じ版のソースコード](https://github.com/AllegroMoltoV/broadcasteract/archive/refs/tags/v0.6.0.zip)と Python 3 を用意する。サンプルはソースコードの `samples/extension/` にある。Python の標準ライブラリだけを使う。

リポジトリのルートで次のコマンドを実行する。生成先には空のフォルダーを指定する。既存ファイルの上書きを防ぐため、同名のファイルがあると処理が停止する。

```powershell
python samples/extension/build.py sky-paths
```

| 生成物 | 内容 |
| --- | --- |
| `Sky-Paths.bactgame` | 本編の Valley、共通のゲーム処理、画像 |
| `Ridge.bactaddon` | 速い周期のステージと専用の背景 |
| `Marsh.bactaddon` | 遅い周期のステージと専用の背景 |
| `LICENSE` | Sky Paths と追加ステージに適用するライセンスの全文 |

## プレイと記録の確認

1. [専用の OBS](../how-to/local.md)で Broadcasteract のゲームソースを追加する。「ゲームパッケージ」で `Sky-Paths.bactgame` を選び、プロパティを閉じる。
2. OBS の「ドック」から「Broadcasteract」を開き、対象のソースを選んで「ゲーム開始」を押す。最初の画面に Valley が表示される。
3. 光が中央の縦線に重なったところで「Mark」を押す。画面に今回の得点と最高得点が表示される。最高得点が増えたらドックの `Storage` が `saved` になるまで待つ。
4. 「Next route」を押すたびに Valley → Marsh → Ridge → Valley と切り替わる。Ridge で最高得点を更新して保存を待つ。
5. ゲームを停止し、`Ridge.bactaddon` を別フォルダーへ移してから再び開始する。Valley と Marsh だけを選択できる。ここで別のステージの記録を更新して保存する。
6. ゲームを停止して元の場所へ Ridge を戻す。ゲームを開始して Ridge を選び、以前の最高得点を確認する。

## 制作例の仕組み

- `build.py` で本編と追加分に共通の `gameId` と `addonVersion` を付けている。追加分の `data.period` が光の往復に必要な更新回数になる。90 更新でゲーム内時間の 3 秒に相当する。
- `main.js` の `start()` で [game.packages](../reference/addon.md) を読み、選択後に取得した周期と背景画像を検査する。本編だけなら「Next route」を隠す。
- `update()` で `dock.event()` を読み、操作後の内容を `dock.show()` で表示する。`render()` で選択中の背景と最高得点を描く。
- [保存機能](../reference/storage.md)を使い、本編と追加ステージの最高得点を 1 つのオブジェクトにまとめる。現在導入していないステージの記録も次の保存に含める。

## 配布

Sky Paths の本編や追加ステージを配布するときは、生成先にある `LICENSE` をパッケージの隣に添える。追加ステージを個別に配布するときも、配布物ごとに `LICENSE` を含める。

[配布手順](../how-to/distribute.md)に沿って、本編と追加分を個別に渡せる。配信者に対象の本編、動作を確認した本体の版、操作方法、素材とコードの利用条件を伝える。追加ステージを選んで本編と同じフォルダーに置き、展開せずに本編を開くよう案内する。更新時に本編の配置場所・名前・ゲーム ID と、各ステージの ID を維持すると、保存済みの記録を引き継げる。
