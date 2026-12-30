# 衣装とステージを切り替えて使用量を調べる

[本体v0.7.0のZIP](https://github.com/AllegroMoltoV/broadcasteract/releases/tag/v0.7.0)とWindows x64版OBS Studio 33.0.3、Python 3.13を使います。追加のライブラリやカメラ、マイク、ソースZIPは不要です。

## 1. 編集用の本編と追加パッケージを作る

[専用OBSの準備手順1〜2](music.md#専用obsで確認する)に沿い、v0.7.0の本体ZIPを使います。普段使うOBSと分けてください。次の例では専用OBSを未起動の状態で`D:\Probe\LayersOBS`に置き、書き込み可能な作業フォルダーでPowerShellを開きます。

配布前の注意点があります。[pack.py](../../tools/pack.py)を使うと、生成したゲームパッケージの`main.js`に共通JavaScriptの`bundleSlot`が直接入ります。元の編集ファイルに変更を加えません。ツールを実行するだけの利用とは配布物の中身が異なります。

共通JSと実習のコード・画像・単音は[GPL-2.0-or-later](../../LICENSE)です。独自の例外を設けていません。配布前に組み合わせたゲーム全体の配布条件と他の素材の利用条件を確認してください。表示を保持し、変更内容と日付を明記します。実習を渡すときは対応する編集用ソース、生成・梱包スクリプト、ライセンス全文をパッケージの外に添えてください。梱包ツールによる自動添付はありません。共通JSの同梱を避ける場合、[取得と解放](../reference/addon.md#選択と解放)を直接使い、[従来の手順](../how-to/distribute.md)で梱包できます。

```powershell
$obs = 'D:\Probe\LayersOBS'
$plugin = "$obs\plugins\broadcasteract"
py -3.13 "$plugin\docs\tutorial\layers.py" Layers
py -3.13 "$plugin\tools\pack.py" Layers\source Layers\Layers.bactgame
```

1行目のパスを環境に合わせます。生成先の`Layers`に新しい名前を使います。編集用の`source`、本編`Layers.bactgame`、追加分`Wood.bactaddon`が並びます。追加分を本編と同じ場所に残します。

## 2. 専用OBSだけで診断を有効にする

```powershell
$previous = $env:ACT_RESOURCES
$env:ACT_RESOURCES = '1'
try {
    $proc = Start-Process "$obs\bin\64bit\obs64.exe" -WorkingDirectory "$obs\bin\64bit" -ArgumentList '--portable','--multi' -PassThru
} finally {
    $env:ACT_RESOURCES = $previous
}
```

初回設定を閉じ、ソースの「＋」→「Broadcasteract」→「ゲームパッケージ」で`Layers.bactgame`を選び、プロパティを閉じます。先に同じPowerShellで対象のUUIDを調べます。

```powershell
$cli = "$plugin\tools\resources.py"
$list = py -3.13 $cli --list --pid $proc.Id | ConvertFrom-Json
$list.sources | Select-Object pid,source,state
$id = $list.sources[0].source
```

新規環境で1件だけ表示される前提です。複数なら対象のUUIDを`$id`に設定します。「ドック」→「Broadcasteract」で対象を選び、「ゲーム開始」を押します。プレイ中に次を実行します。何度でも取得できます。

```powershell
py -3.13 $cli --pid $proc.Id --source $id
```

約12秒で自然終了します。再開時に`session`が変わります。診断を無効に戻すには専用OBSを閉じ、環境変数を指定せずに起動します。

|ゲーム内の時間|表示|
|---|---|
|0〜4秒|Ice。青い地面で8体が歩きます。衣装だけ色が変わります|
|4〜8秒|Forest。緑の地面と2色の衣装に替わります|
|8〜12秒|Ice。地面と衣装が元に戻ります|

切替中に短くLoadingが出ます。追加分がない場合も本編だけで動き、Iceのまま衣装が替わります。1、3、5、7、9、11秒付近で単音を鳴らします。

[診断JSON](../reference/layers.md#診断)の`current.assets`が準備後に5件になります。16×9枚の地形を4×3枚ずつまとめた画像で描きます。整列時の`current.draw`は地形12、動く点24、体と服16、表示20の計72です。縦横の境界で地形が20に増え、効果音と重なると`peak.commands`が81になります。終了後に`current`が`null`になります。

## 3. 自作コードを残して共通JSを更新する

`Layers\source\main.js`の`#ffce55`を`#ff66aa`に変え、保存します。実習の生成スクリプトを再実行する必要はありません。

```powershell
$before = (Get-FileHash Layers\source\main.js).Hash
py -3.13 "$plugin\tools\pack.py" Layers\source Layers\Layers.bactgame --replace
$before -eq (Get-FileHash Layers\source\main.js).Hash
```

終了コード0と`True`を確認し、ゲームを停止して「再読み込み」→「ゲーム開始」でピンク色の衣装を確認します。共通JSの新版を使うときも、新版の`pack.py`を指定して同じ編集用フォルダーから再梱包します。梱包済みの`main.js`を編集元に戻さないでください。

自作ゲームへの導入では、[共通JSの使用例](../reference/layers.md#素材の切替)に沿って選択と取得結果の利用を記述します。編集用フォルダー直下の`manifest.json`と`main.js`、`images/*.png`、`audio/*.wav`、`music/*.mid`、`data/*.json`が梱包対象です。出力先をその外に指定します。`--replace`で上書きする対象は指定した本編だけです。

任意の自動確認には[同梱ツール](../how-to/local.md#midilabを自動確認する)を使えます。新しい複製先を準備し、ゲームの引数を`Layers\Layers.bactgame`、待ち時間を`--wait-end 20`に替えます。初回と再開で各360更新と自然終了を確認します。
