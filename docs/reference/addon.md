# 追加パッケージと game.packages

[ゲームパッケージ](term.md)にステージや素材を追加できる。本体v0.5.0以降と[API版3のゲーム](game.md)を使う。実行する JavaScript を本編の `main.js` に限定する。動作例と配布手順は[追加ステージの制作例](../tutorial/extension.md)を参照。

## 配置と更新

本編の `.bactgame` と同じフォルダーの直下に `.bactaddon` を置く。両方とも内部形式は ZIP。配信者が OBS で選ぶファイルは本編だけでよい。専用インストーラーや追加のソースを使わない。ファイルを入れ替えたら「再読み込み」を押す。実行中の再読み込みでプレイが初期状態に戻るため、事前に[保存状態](storage.md)を確認する。

## マニフェスト

本編で追加分を受け付けるには `gameId` と `addonVersion: 2` を指定する。追加パッケージの例を示す。

```json
{"gameId":"example.sky-paths","addonVersion":2,"id":"ridge","name":"Ridge","version":"1.0.0",
 "bundles":[{"id":"route","metadata":{"name":"Ridge","type":"stage","recordId":"ridge"},
             "assets":["sky.png"],"data":"data/route.json"}]}
```

本編と追加分でそれぞれ独立した `bundles` 配列を同じ書式で指定する。各項目に固有の ID と `assets` 配列を指定する。ID は英小文字・数字で始まる 1〜63 文字で、途中にピリオド、ハイフン、下線も使える。パッケージ ID の `base` を本編に予約する。

素材名には images/ 直下の PNG と audio/ 直下の WAV のファイル名を指定する。本体v0.6.0以降では music/ 直下の [MIDI](music.md) も登録できる。素材を複数の集合に重複登録できない。未登録の本編素材は常駐し、追加分には全素材の登録が必要になる。任意の data に data/ 直下の JSON オブジェクトのパスを指定する。追加分にコードを置けない。

## 選択と解放

v0.7.0以降に同梱する[共通JavaScript](layers.md#素材の切替)で、選択変更と失敗時の解放をまとめられる。[衣装とステージの実習](../tutorial/layers.md)で導入と更新を試せる。

`game.packages` に本編と検査を通った追加の id、name、version、gameId、addonVersion、bundles が入る。各バンドルの id と任意の metadata オブジェクトを使い、取得前に一覧を作る。記録用 ID の重複をゲームで検査する。表示順と表示名を保存キーに使わない。

以下は呼び出しの順序を示す断片。取得・描画・解放をそれぞれコメントに示すタイミングに分ける。

```js
// update 内で選択時に一度だけ要求
route = assets.acquire("ridge", "route");
// 以降の update で route.status と route.error を確認
// render では ready の間だけ描画
if (route.ready) draw.image(route.image("sky.png"), 0, 0, 640, 360);
// 選択を変える update で解放
route.release();
```

状態は loading、ready、error、released。準備後に data と files を確認し、画像に image(name)、効果音に sound(name) の戻り値を使う。参照を保存データに含めない。取得ごとに解放する。待機中でも解放でき、他の取得者が残る間は実体を共有する。最後の解放後、回収を待てば収まる要求を保留する。併用超過なら不要な集合を解放し、単独超過なら素材量を減らす。差し替え後に再読み込みする。失敗時に常駐画面で選び直せるようにする。

追加はファイル名順に検査し、同じ ID の最初の有効なファイルを採用する。更新時に旧版を残さない。試作形式 1 を使う作品では、一覧用の情報を metadata に移し、地形などの本体を別の JSON 項目に分ける。[制作例](../tutorial/extension.md) を参照する。

## 目録と取得の上限

同じフォルダーにある追加ファイルの先頭32本をファイル名順に調べる。1本の manifest.json と個別の JSON データに各64 KiB、採用したマニフェストの元のバイト数に本編込みで合計256 KiBを割り当てる。空白と metadata も数える。同時に保持する取得オブジェクトの上限を64件とする。素材とパッケージの上限を[ゲーム仕様](game.md#実行時の上限値)に示す。

取得と解放を update 内で行う。状態を update または render で読む。error の値に応じて次の操作を変える。

| 理由 | 対処 |
| --- | --- |
| `changed` | 読めないファイルや差し替えたファイルを確認し、再読み込みする |
| `in-use` | 併用している不要な素材を解放して再取得する |
| `limit` | 常駐分と要求分の素材量や件数を減らす |
| `midi` | SMFの形式、イベント密度、取得時の容量を確認する |
| `invalid`、`invalid-or-limit` | ZIP 内のデータ、形式、復号後の大きさを確認する |
| `unknown-or-full` | 目録の ID と未解放の取得件数を確認する |
| `load` | 読み込み環境を確認して再試行する |
