# Spin It! 1.1.0

Copyright 2026 AllegroMoltoV. GPL-2.0-or-later.

[遊び方](../../docs/how-to/play.md#spin-it) · [API版3](../../docs/reference/api2.md)

リポジトリのルートで `python samples/spin-it/build.py Spin-It.bactgame` を実行すると、保存済みのPNGとWAVからゲームパッケージを作れます。ライセンス全文をZIPコメントに収録します。

画像と効果音を作り直す場合だけ、Windowsで `tools/requirements.txt` の依存とDejaVu Sans Bold、DejaVu Sans Bold Obliqueを用意し、`python samples/spin-it/tools/art.py` を実行します。生成先のimagesとaudioを上書きします。フォント本体と生成器をゲームパッケージに含めません。
