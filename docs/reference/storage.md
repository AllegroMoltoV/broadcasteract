# 設定と記録の保存

[ゲームパッケージ](term.md)の `manifest.json` に `"gameId": "example.climb"` を追加する。[API版3](game.md) のゲームで利用できる。本体v0.5.0から対応する。旧版の本体でも動かす作品では `typeof storage !== "undefined"` を先に調べる。

`gameId`は1〜63文字。先頭に半角英小文字または数字を使い、2文字目以降にピリオド、下線、ハイフンも使える。

## JavaScript API

| 呼び出し | 戻り値と動作 |
| --- | --- |
| `storage.load()` | ゲーム開始時に読み取った文字列を返す。初回、無効時、読み取り失敗時の戻り値は `null`。実行中に保存しても、この初期値を変更しない |
| `storage.save(text)` | `update(dt)` 中に保存を要求する。受け付けると `true`、保存機能が無効またはエラー状態なら `false` を返す。1 回分の記録全体を渡す |
| `storage.status()` | 下表の状態名を返す。保存完了の表示には `saved` を使う |

入力は UTF-8 で 1〜16,384 バイトの文字列に限り、NUL を除く。文字列以外で `TypeError`、空文字列、容量超過または NUL を含む文字列で `RangeError` が発生する。ゲーム更新以外で保存を要求するとゲームが停止する。

| 状態 | 意味 |
| --- | --- |
| `disabled` | ゲームに `gameId` がない |
| `ready` | 起動時の読み取りを終えた。初回の起動でもこの状態になる |
| `pending` | 保存を受け付けた。ディスクへの反映を待っている |
| `saved` | 直近の保存が完了し、ほかに書き込みを待つデータがない |
| `error` | 保存先の準備、読み取り、整合性の検証、書き込みのいずれかに失敗した。実行中の上書きを防ぐため、次のゲーム開始まで保存を無効にする |

## 保存の例

本編と追加ステージで設定を共有する。ステージ別の記録に使う識別子をゲームで決める。追加ステージを外した後も記録を残せるよう、起動時に読み取った全件を保持する。

```js
let record;
function start() {
    const raw = storage.load();
    record = raw === null
        ? {version: 1, volume: 0.5, stages: {}}
        : JSON.parse(raw);
    if (record.version !== 1) throw Error("Unsupported record version");
}

// update(dt) から着地時や登頂時に呼び出す。
function remember(stageId, height, cleared) {
    const key = "stage:" + stageId;
    const old = record.stages[key] || {best: 0, cleared: false};
    if (height <= old.best && (!cleared || old.cleared)) return;
    record.stages[key] = {
        best: Math.max(old.best, height),
        cleared: old.cleared || cleared
    };
    const text = JSON.stringify(record);
    try {
        if (!storage.save(text)) return "unavailable";
    } catch (e) {
        if (!(e instanceof RangeError)) throw e;
        return "too-large";
    }
    return "pending";
}
```

この例の JSON 文字列は空文字列や NUL を含まない。too-large なら保存できなかったことを操作パネルで知らせ、既存の記録を削らずにプレイを続ける。受付後の失敗を storage.status() で確認する。

この例では記録を更新した時点で書き込みを要求する。初回起動と保存失敗を区別するには `storage.status()` を使う。実際のゲームでは読み取った値の形式と範囲を確認し、未対応のデータを上書きしない。保存する内容の版管理と移行をゲーム制作者が行う。

## 保存の単位と失敗時の挙動

- 本体が管理する保存先は OBS の設定フォルダー内の `plugin_config/broadcasteract/saves`。ゲームにファイル操作を公開しない。機密情報を保存しない。
- 本編の正規化した絶対パスと `gameId` の組で保存先を分ける。ファイル名や配置先を変えると新しい保存先になる。更新するときは同じ場所、同じ名前、同じ `gameId` を維持する。この組を引き継ぐパッケージには既存記録が渡るため、信頼できる更新だけを使う。
- ゲーム更新の結果を本体が採用した後、別スレッドで書き込む。同じ更新で複数回保存すると、最後に受け付けた文字列が残る。書き込みを待つデータも最新の 1 件にまとめる。
- 同じ場所の同じゲームを複数のソースで使用すると記録を共有する。別の実行が記録を変更した後で古い記録を保存すると、上書きを拒否して `error` を返す。ゲームを再起動して最新の記録を読み込む。
- 一時ファイルへの書き込みを終えてから、保存済みファイルを置き換える。OBS の異常終了で書き込み待ちの変更を失う可能性がある。`stop()` の呼び出しも保証されないため、記録を更新した段階で保存する。

設計の根拠を[判断010](../decision/010-extension.md)に示す。
