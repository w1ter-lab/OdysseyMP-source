# Building OdysseyMP on Windows

These instructions build the **campaign edition** from this repository. For the original release build, use the matching `EngineSource.zip` in the Force Bond update package. See [project history](README.md#project-history) and [COPYING](COPYING) for attribution and licensing.

## 1. Prepare the toolchain

Use **Developer PowerShell for VS 2022** with the x64 C++ tools, a Windows SDK, CMake and Ninja. Set `VCPKG_ROOT` to an existing vcpkg checkout with a bootstrapped `vcpkg.exe`. Run the following commands at the repository root.

```powershell
$ports = @(
    'boost-program-options', 'boost-exception', 'boost-json', 'boost-regex',
    'libmad', 'openal-soft', 'sdl3', 'gamenetworkingsockets', 'gtest',
    'ffmpeg[avcodec,avformat,swresample,swscale]'
)
& "$env:VCPKG_ROOT/vcpkg.exe" install --triplet x64-windows @ports
```

## 2. Configure and build

```powershell
$configure = @(
    '-S', '.', '-B', 'build', '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Release',
    "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake",
    '-DVCPKG_TARGET_TRIPLET=x64-windows', '-DVCPKG_MANIFEST_MODE=OFF',
    '-DREONE_NETWORK=ON', '-DENABLE_MOVIE=ON', '-DBUILD_TESTS=ON',
    '-DBUILD_LAUNCHER=OFF', '-DBUILD_TOOLKIT=OFF', '-DBUILD_DATAMINER=OFF',
    '-DBUILD_GFF2JSON=OFF', '-DBUILD_UNERF=OFF', '-DBUILD_NCSRUN=OFF',
    '-DBUILD_TEXGEN=OFF'
)
cmake @configure
cmake --build build --parallel 6 --target engine odysseymp_regression_tests
```

Check the configure log for **GameNetworkingSockets found**. CMake can fall back to a build without that transport if the dependency is missing. FFmpeg provides movie playback. The executable is `build/bin/engine.exe`. Keep the generated shaders and runtime libraries beside it.

If Ninja misses header changes with a localized MSVC installation, set the CMake cache variable `ODYSSEYMP_MSVC_INCLUDE_PREFIX` to the exact prefix printed by `cl /showIncludes`. Reconfigure in a fresh build directory after changing the toolchain or triplet.

## 3. Run tests

The focused Windows regression suite runs directly. It includes local host and guest sessions, inventory, reconnection, snapshots and Discord IPC checks.

```powershell
& ./build/bin/odysseymp_regression_tests.exe --gtest_brief=1
```

The optional retail Force power test reads `k_sp1_generic.ncs` when `FORCEBOND_TEST_FORCE_NCS` points to your local copy. It skips if the variable is unset. Do not commit the game script.

For the broader engine suite, build the separate `tests` target first.

```powershell
cmake --build build --parallel 6 --target tests
& ./build/bin/tests.exe --gtest_brief=1
```

The [Linux workflow](.github/workflows/build-test-linux.yml) runs [tools/cloud/linux_test.sh](tools/cloud/linux_test.sh) with movie playback disabled.

## 4. Test co-op locally

Use a separate test directory and the **same executable** on every peer. The network handshake includes both the protocol version and a hash of the executable. A source build cannot be mixed with a different packaged binary. Keep your regular installation and saves separate from test runs.

The Windows release uses the name `OdysseyMP.exe` and loads `steam_api64.dll` at runtime. Steam sessions require the appropriate Steam runtime, a running Steam client and a licensed installation of KOTOR II. The launcher passes `--steam 1`, `--forcebond-settings <user INI>` and `--coop-mode story` or `--coop-mode free` (Story+).

Local regression tests do not certify every story branch or a full internet lobby. When filing an issue, distinguish a local test build from a packaged Force Bond release.
