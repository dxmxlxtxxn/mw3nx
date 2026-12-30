# Privacy: anonymous performance reports

mw3nx can send short, anonymous performance reports. They let the port be tuned with numbers from many consoles,
not just one. **They are off unless you say yes**, in the installer or in the toml.

## What a report contains

Each report is one line of text that covers one level you played (a map or a mission):

| Field | Meaning |
|---|---|
| `v` | mw3nx version (for example `0.2.1`) |
| `g` | `mp` (multiplayer) or `sp` (campaign) |
| `map` | the level's internal name (for example `mp_dome`) |
| `s` | seconds played on it, loading screens left out |
| `avg`, `p1`, `p5`, `p50` | average frames per second, and the fps of the worst 1 %, 5 % and 50 % of those seconds |
| `u30`, `u50` | seconds under 30 and under 50 fps |
| `h45` | frames that took over 45 ms (stutters) |
| `dock` | 1 docked, 0 handheld |
| `model` | the console model number (original, Lite, OLED…) |
| `cpu`, `gpu`, `emc` | CPU, GPU and memory clocks in MHz (shows overclocking) |
| `res` | the game's internal resolution |
| `run`, `n` | a random number made fresh each time the game starts, and the level's order in that run. They group one run's lines together and say nothing about you or your console |
| `part` | 1 when the game was closed in the middle of the level |
| `ring`, `tot`, `t1`-`t3` | how busy the game's threads were, in % of one CPU core: the render thread, all threads together (400 = the 4 cores), and the three busiest others with a short name from the game itself (for example `t1=MainXThr:62`). Read from the counter the console already keeps for every thread |
| `gpuw` | how long, in % of the level's time, the game waited for the GPU to finish its work (tells a GPU-bound level from a CPU-bound one) |
| `soc`, `socmax` | the console chip's average and highest temperature during the level, in degrees C (tells a hot console from a heavy level) |
| `k` | a checksum, so lines that the game did not write can be thrown away |

**Freeze reports.** When the game freezes (it stops drawing), it can also send up to 4 short event lines in that
run. Each one has `v`, `g`, `map`, `model`, `run` and `k` as above, plus:

| Field | Meaning |
|---|---|
| `ev` | `stall` (no new frame for 20 s) or `turnstile` (a game thread waited over 2 s for its turn in the game's job system) |
| `swaps`, `packets`, `draws`, `cut_waits` | (`stall`) frames drawn so far, and the GPU commands the game sent in the last 20 s |
| `kind`, `at`, `wait`, `pend`, `served`, `passed`, `last_s` | (`turnstile`) which job-system lock or gate, its address in the game's memory, the seconds waited, how many threads wait, whether the thread whose turn it is got it, and how long ago the last turn was |
| `waiter`, `serving`, `last` | (`turnstile`) the names of the game threads involved, as the game names them (for example `MainXThread`, `Worker1`) |

**Pipeline lists.** On a map or mission that mw3nx does not ship a pipeline list for yet, the game records which
GPU pipelines the level uses, so the level loads them in advance next time instead of stuttering. The list stays on
your SD card (`pipelines/` in the game's folder), and is sent once compressed, in one or a few lines (`ev=plist`),
when the level ends; it is sent again only if it grows by a tenth. It holds GPU state settings and fingerprints of
the game's shaders: nothing about you, and no game files. The lists from all players are merged into the next release,
so everyone gets those levels without the stutter.

**It never contains:** your user name or gamertag, your console's serial number or any other ID that stays the same,
your saves, your game files, your contacts or friends, or what you type.

## Where it goes and who sees it

Reports are sent over HTTPS to a Google Form owned by the mw3nx maintainer, and land in a private spreadsheet that
only the maintainer reads. Google receives the connection, as with any website, but the form does not record your
IP address or Google account. The numbers may be published in summary form (for example "Dome averages 58 fps
docked").

## When it sends, and the cost to the game

- **Never while you play a level.** A report is sent when the level ends (on the loading screen), or about a minute
  after the game starts, for a report the previous session could not send.
- One try with a few seconds' limit. With no internet the report waits on the SD card, at most 20 of them, and is
  sent next time.
- It runs at the lowest thread priority on the console, and the encryption runs in the console's own system
  service, not in the game. The numbers come from counters the game already keeps.
- Every 5 minutes the current level's line, a few hundred bytes, is saved to `logs/rex/perf_current.txt`, so a
  level is not lost when you close the game in the middle of it.

The waiting reports are in `logs/rex/perf_pending.txt` inside the game's folder on the SD card, so you can read
exactly what is sent.

## Turning it on or off

- **The installer** asks once. Your answer is saved in `perf_reports.txt` in the game's folder
  (`sdmc:/atmosphere/contents/01F2D6C0A9E50000/`), containing `yes` or `no`. Edit it at any time.
- **The toml** decides over that file: add `mw3nx_perf_reports = false` (or `true`) to `mw3mp.toml` and
  `mw3sp.toml`.

The code is in [`mw2mp/src/mw2mp_perf_reports.cpp`](mw2mp/src/mw2mp_perf_reports.cpp).

# The new-version check

When the installed game starts, it asks GitHub once for the newest mw3nx release
(`api.github.com/repos/dxmxlxtxxn/mw3nx/releases/latest`). It sends nothing about you; GitHub sees the request as
it would from a browser. If a newer version exists, a screen before the game offers to download its NSP to
`sdmc:/mw3nx/`. It never installs anything, and never runs once the game has started.

To turn it off, add `mw3nx_update_check = false` to `mw3mp.toml` and `mw3sp.toml`.
