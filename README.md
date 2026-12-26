# OdysseyMP

**The co-op engine behind [Force Bond](https://force-bond.pages.dev/) for Star Wars: Knights of the Old Republic II — The Sith Lords.** Developed by [Syndicate Corp.](https://www.youtube.com/@Syndicate_Corp)

[Get the launcher](https://github.com/w1ter-lab/ForceBond-Launcher/releases/latest) · [Installation guide](https://force-bond.pages.dev/docs) · [Build on Windows](ODYSSEYMP-BUILD.md) · [Discord](https://discord.gg/9bPWjkaqBn)

## Play the campaign together

One player hosts the world and keeps the campaign save. Guests join through Steam, explore the same areas, fight alongside the host and take part in conversations.

| Mode | Party size including host | Who you play | Inventory |
| --- | --- | --- | --- |
| **Story** | Up to 3 | The host leads the party. Guests control companions. | Shared party inventory |
| **Story+** | Up to 8 | Each player brings a character. | Separate inventories with item trading |

1. Each player needs a Steam copy of KOTOR II installed on Windows.
2. Extract the [launcher ZIP](https://github.com/w1ter-lab/ForceBond-Launcher/releases/latest/download/ForceBond-Launcher.zip). Keep `ForceBond.exe` and `ForceBond.Updater.exe` together.
3. Start `ForceBond.exe`, install the latest update and choose the same mode as your friends. Co-op requires no Discord login.
4. The host starts or loads a game and presses **F8** to invite friends. Guests accept the Steam invite from the main menu.

## What's in this repository

This is the **campaign edition** of OdysseyMP. It combines the last campaign-only source snapshot (0.5.16) with the campaign changes from the Force Bond 0.6.1 release line.

- **Lobby rules** let the host set party size, area transition permissions, guest pausing, reply voting and enemy scaling.
- **Shared decisions** let guests suggest dialogue replies. The host sees the votes and makes the final choice.
- **Party coordination** includes map pings, objective tracking and field aid. Story+ players can trade part of an item stack.
- **Campaign fixes** cover reconnects, guest loot after loading a save, mines, cinematic playback and texture loading. Pending connections count toward the lobby limit.

The **Creator editor**, its 3D preview bridge and the custom mission runtime are outside this source tree. The [Force Bond launcher](https://github.com/w1ter-lab/ForceBond-Launcher) is distributed separately. For the engine source corresponding to the packaged 0.6.1 executable, use `EngineSource.zip` in the full Force Bond update package.

## Build and contribute

Follow the [Windows build and test guide](ODYSSEYMP-BUILD.md). The CMake target `engine` builds `engine.exe`. The distributed engine is named `OdysseyMP.exe`.

**All players in a development session need the same engine binary.** The handshake checks the executable hash and network protocol. A local campaign build will not join a session running the packaged executable.

| Working on | Start here |
| --- | --- |
| Engine structure | [Architecture](docs/ARCHITECTURE.md) |
| Hosting and replication | [Session code](src/libs/game/coopsession.cpp) and [wire protocol](include/reone/net/protocol.h) |
| Lobby and dialogue rules | [Lobby rules](src/libs/game/cooplobbyrules.inc) and [reply voting](src/libs/game/coopvote.inc) |
| Co-op regressions | [Session tests](test/game/coopnet.cpp) and [test targets](test/CMakeLists.txt) |

When [reporting a bug](https://github.com/w1ter-lab/OdysseyMP-source/issues), include the build or commit, mode, host or guest perspective, area, active mods and steps to reproduce. Remove personal data from logs before posting.

## Project history

Syndicate Corp. built OdysseyMP on [McChaffeeFAF/kotor-coop at 36afec0](https://github.com/McChaffeeFAF/kotor-coop/tree/36afec05e1395d3ec84be32dbab357e2116f27be), based on [reone](https://github.com/seedhartha/reone) by seedhartha and its contributors. The modawan fork and other ports contributed substantial parts of this tree. Thank you to BruhfessorX for packaging fixes and to everyone listed in [CONTRIBUTORS](CONTRIBUTORS).

## License and game data

The engine is distributed under the GNU GPL. See [COPYING](COPYING) and the license headers in individual files. The original [MIT notice](LICENSE) from the repository's initial commit is preserved. It does not replace the GPL terms on the engine. Third-party components retain their own notices.

Force Bond is an unofficial, non-commercial fan project. The game and Steam runtime are supplied separately. Star Wars, Knights of the Old Republic and related names belong to their respective owners. This project is independent of Lucasfilm, Disney, BioWare, Aspyr and Electronic Arts.
