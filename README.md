# OdysseyMP

**The open-source engine behind [Force Bond](https://force-bond.pages.dev/), developed by Syndicate Corp. for Knights of the Old Republic II — The Sith Lords.**

OdysseyMP lets a host and guests play the KOTOR II campaign together. The host runs the game world and coordinates combat, conversations, area transitions and checkpoints.

| Mode | Players | Party and inventory |
| --- | --- | --- |
| Story | Up to 3 | Share the campaign party and its inventory. |
| Story+ | Up to 8 | Bring individual characters with their own inventories. |

## Play Force Bond

1. Install your own Steam copy of KOTOR II on Windows.
2. Download the [Force Bond launcher](https://github.com/w1ter-lab/ForceBond-Launcher/releases/latest/download/ForceBond-Launcher.zip) and extract both executables into the same folder.
3. Start `ForceBond.exe`, accept the engine download and select Story or Story+.
4. Start or load a game and invite your friends through Steam.

Co-op requires no Discord login. See the [installation guide](https://force-bond.pages.dev/docs) for setup and troubleshooting.

## Build OdysseyMP

This repository contains the engine source. See [Windows build instructions](ODYSSEYMP-BUILD.md) for dependencies and configuration. The CMake target is `engine`. Force Bond distributes the resulting executable as `OdysseyMP.exe`.

The [launcher and updater](https://github.com/w1ter-lab/ForceBond-Launcher) are maintained separately. Game data must come from each player's installation. Campaign testing is ongoing. See the [tested routes](https://force-bond.pages.dev/#campaign).

## Project history

Syndicate Corp. built OdysseyMP on [McChaffeeFAF/kotor-coop at 36afec0](https://github.com/McChaffeeFAF/kotor-coop/tree/36afec05e1395d3ec84be32dbab357e2116f27be), which builds on [reone](https://github.com/seedhartha/reone). The original authors retain their copyrights. See [COPYING](COPYING) for the GPL license and [CONTRIBUTORS](CONTRIBUTORS) for upstream credits.

## Credits

This project builds on the work of:

- **reone** by seedhartha and its contributors, the engine this project is based on;
- the **modawan** fork, whose commits form a large part of this tree;
- the forks and ports credited in [CONTRIBUTORS](CONTRIBUTORS);
- contributors to this project, including **BruhfessorX** (packaging fixes).

Thank you to all of them. The full list is in [CONTRIBUTORS](CONTRIBUTORS).

## This is a fan project

This is an unofficial, non-commercial fan project. It is not affiliated with, endorsed
by or connected to Lucasfilm, Disney, BioWare, Aspyr or Electronic Arts. Star Wars,
Knights of the Old Republic and related names are trademarks of their respective
owners. You need your own, legally obtained copy of the game. This repository contains
no game files.

Licence: GPL-3.0, see [COPYING](COPYING). Source files keep their copyright headers.
