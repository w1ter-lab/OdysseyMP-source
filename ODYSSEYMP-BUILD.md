# Building OdysseyMP for Force Bond

See [project history](README.md#project-history) for attribution and [COPYING](COPYING) for the license.

Windows build: Visual Studio 2022 C++ x64 tools, CMake/Ninja, vcpkg x64-windows.
Install vcpkg ports boost-program-options boost-exception boost-json libmad
openal-soft sdl3 gamenetworkingsockets gtest and ffmpeg[avcodec,avformat,swresample,swscale]. Use the vcpkg toolchain file.
Configure Release with BUILD_TESTS=ON, REONE_NETWORK=ON, ENABLE_MOVIE=ON,
BUILD_LAUNCHER=OFF, BUILD_TOOLKIT=OFF, BUILD_DATAMINER=OFF,
BUILD_GFF2JSON=OFF, BUILD_UNERF=OFF, BUILD_NCSRUN=OFF, BUILD_TEXGEN=OFF.
Build targets engine and odysseymp_regression_tests. See the root CMakeLists
and existing tools/dev build scripts for platform/dependency configuration.
On localized MSVC, ODYSSEYMP_MSVC_INCLUDE_PREFIX must match showIncludes output
including its trailing space; it controls Ninja header dependency tracking.

The native engine loads steam_api64.dll dynamically beside its executable.
Steam interfaces used are SteamUser_v023, SteamFriends_v018,
SteamMatchmaking_v009, SteamApps_v008 and SteamNetworkingSockets_SteamAPI_v012.
The launcher launches with --steam 1, --forcebond-settings <user INI>, and
--coop-mode story or free (Story+). Steam must be running with licensed KOTOR II.
No game assets or Steam SDK secrets are included in source. Obtain compatible
Steam runtime under applicable Valve distribution terms. The local build's
runtime was taken from an installed steamworks.js win64 distribution; its
exact hash is recorded by the package manifest, not represented as newly
built engine code. Third-party runtime notices are under Engine/licenses.

FMV playback is enabled and uses the original installed game videos. Original-game save import,
full campaign compatibility and internet sessions with 3/8 authenticated
accounts have not been certified. Native saves live separately in AppData.
Local direct networking remains available for isolated developer tests.
