# Balance It! 1.0.1

Copyright 2026 AllegroMoltoV. Code, artwork, synthesized sounds and generation tools are licensed under [GPL-2.0-or-later](../../LICENSE).

[Play with your avatar](../../docs/how-to/play.md#balance-it) · [Gameplay](https://youtu.be/cfFiY2ynjLI) · [API version 3](../../docs/reference/api2.md)

From the repository root, run `python samples/balance-it/build.py Balance-It.bactgame` with a new output path. Keep the game package intact in OBS. Run `node tests/balance.js` for the simulated checks.

The game uses a transparent upper-body silhouette. In `main.js`, `locate` estimates the top and horizontal center of the head. `track` sets the target for the tray. In `advance`, contact hides the lower basket's noodles immediately, while scoring requires seven consecutive stable updates.

Only artwork maintainers need the packages pinned in `tools/requirements.txt`. To regenerate the tracked images and sounds, use a virtual environment with those dependencies and run `python samples/balance-it/tools/art.py` on Windows with Arial Bold installed. This overwrites the PNG and WAV files. The font is not distributed.
