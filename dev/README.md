# Riptide development notes

`submission/` holds the engine. `dev/` holds the tools used to make it; none of them are needed to run it.

| File | Purpose |
|---|---|
| `build.sh [HID] [OUT]` | builds the engine and tools (default network width 256, into `/tmp`) |
| `datagen.cpp` | multi-threaded self-play; also records searches after a random move, so the network sees blunders |
| `train.cpp` | CPU trainer (Adam, 12-fold board symmetry, search score / result blend 0.65 / 0.35) |
| `loop.sh` | alternates self-play and training |
| `match.py`, `ab.sh`, `ref.cpp` | colour-swapped matches, option A/B tests, rules arbiter |
| `spsa.cpp` | in-process parameter tuner |
| `verify.js`, `acctest.cpp` | rules check against `cascade/rules.js`; incremental-update checks |
| `play.js` | play a game by hand against the engine |

Engine options can be set on the command line for tests: `engine net=FILE lmrDiv=140 ...`.

## What was measured (self-play Elo, which overstates differences against other engines)

| Change | Elo |
|---|---|
| Learned evaluation against material count | 80-0 |
| Quiescence search on gains of 2 or more | about +270 |
| First SPSA tune | +61 |
| Correction history (tall-stack key), then four mixed keys | +80, +36 |
| Successive self-play generations | +45 to +130 each step |
| 256 against 128 hidden units | -10 at 15 ms, +26 at 50 ms |
| Tried without a clear gain | policy move ordering, threat inputs, singular extensions, second SPSA tune |
