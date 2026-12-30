# 配信者の操作パネル

OBS の「ドック」→「Broadcasteract」で [ゲームソース](term.md) を選ぶ。停止中も「ゲーム開始」「ゲーム停止」「再読み込み」の操作欄を表示する。初回の候補が 1 件なら自動選択する。対象を削除した後に選び直す。開始するにはゲームソースを表示する。停止中の再読み込みで再検査し、実行中なら最初から始める。プロパティで入力とパッケージを設定する。マウスのほか Tab → Space で操作できる。

ドックの表示はゲームの映像に含まれない。デスクトップの画面キャプチャには映り得る。ゲームが取得できる情報を操作した部品のIDと値に限定する。ファイルやOSのキー入力にアクセスする機能を提供しない。[設計判断010](../decision/010-extension.md)を参照。

v0.9.1以降では、ゲームが宣言した音声入力が未割り当てのとき、ドックとプロパティに案内が出る。映像入力も未割り当てなら両方を示す。映像入力を宣言したゲームの開始には映像の割り当てが必要。音声入力を割り当てずに開始・継続できる。プレイ中もプロパティの「音声入力」で音源を変更・解除できる。

## v0.8.0以降でゲームソースごとに音量を調整する

「[BGM音量](term.md)」「[SE音量](term.md)」の2本で選択中のゲームソースだけを調整する。初期値の100%で従来の音量、0%で消音する。消音中も演奏と効果音の再生位置が進む。マイクの入力判定に影響しない。

同じゲームを別々に登録すると、OBSが登録ごとに値を保存する。同じソースを複数のシーンで参照すると値を共有する。ソースを選び直すと2本の表示が切り替わる。ゲームの16部品枠を使わず、`dock.event()`にも届かない。ゲーム側で[音量の倍率](music.md)を指定しても、配信者の設定を読み書きできない。

## ゲーム制作者向けAPI

本体v0.5.0以降の[API版3](game.md)で使える。マニフェストの追加設定は不要。どちらの関数も `update(dt)` の中で使う。

| 関数 | 動作 |
| --- | --- |
| `dock.event()` | 操作があれば `{id, value}` を一度だけ返す。操作がない場合と同じ更新での2回目以降の呼び出しで `null` を返す |
| `dock.show(rows)` | 配列の順に部品を並べる。1回の更新につき1回まで。更新ごとに現在の表示を渡す。呼び出し自体を省くと表示が消える。`dock.show([])`も有効。引数なしの`dock.show()`はエラーになる |

### 部品

全項目で `label` に空でないUTF-8の文字列を指定する。上限は191バイト。操作する部品には1〜47バイトの `id` を必ず付ける。半角英数字と `_`、`-`、`.` が使える。同じ配列内でIDを重複させない。部品の上限は合計16件。不正な値や更新中の2回目の表示指定でゲームが停止する。

| type | 用途 | 指定するvalue | 操作時のvalue |
| --- | --- | --- | --- |
| text | 説明 | 不要 | 操作なし |
| meter | 計測結果 | 0〜1の数値 | 操作なし |
| button | 決定・選択 | 不要 | 1 |
| slider | 連続値の調整 | 0〜1の数値 | 0〜1を0.01刻み |
| checkbox | 項目の有効化 | 0または1の数値 | オフで0、オンで1 |

ゲームが設定値を管理する。操作を受け取ったら新しい値を次の表示に含める。スライダーをマウスで動かすと、離したときに操作が確定する。次の更新に送る操作は1件まで。同じスライダーとチェックボックスへの連続操作では最新の値を使う。操作が送られる前の別の操作やボタンの連打をまとめて処理しない。表示項目の構成や操作部品のラベルが変わると、送信前の操作を破棄する。別の処理を行うボタンには別のIDを割り当てる。

## 例

開始前に難易度を選び、開始後に戻るボタンを出す。画面の文字と操作パネルの表示に同じ状態を使う。

```js
let difficulty, playing;
function start() {
    difficulty = 0.5;
    playing = false;
}
function update(dt) {
    const action = dock.event();
    if (action && action.id === "difficulty") difficulty = action.value;
    if (action && action.id === "start") playing = true;
    if (action && action.id === "back") playing = false;
    dock.show(playing ? [
        {type: "button", id: "back", label: "戻る"}
    ] : [
        {type: "slider", id: "difficulty", label: "難易度", value: difficulty},
        {type: "button", id: "start", label: "始める"}
    ]);
}
function render() {
    draw.text(playing ? "プレイ中" : "難易度 " + Math.round(difficulty * 100), 40, 40, 32);
}
function stop() {}
```

## OBS スクリプトからの共通操作

通常版と検証版で対象ソースの `obs_source_get_proc_handler` を取得し、`broadcasteract_command` を呼び出す。文字列の `action` に `start`、`stop`、`reload` のいずれかを渡す。出力の `accepted` が真なら要求を受け付けた。完了時の状態をプロパティの `status` で確認する。実行中の表示は日本語で「実行中」、英語で「Running」となる。Lua の呼び出し例を示す。

```lua
local cd = obslua.calldata_create()
obslua.calldata_set_string(cd, "action", "start")
local handler = obslua.obs_source_get_proc_handler(game)
local called = obslua.proc_handler_call(handler, "broadcasteract_command", cd)
local accepted = called and obslua.calldata_bool(cd, "accepted")
obslua.calldata_destroy(cd)
```

既存ホットキーの ID は `broadcasteract.start` と `broadcasteract.stop`。ゲーム内のボタンを押す検証用の処理と共通操作を分ける。
