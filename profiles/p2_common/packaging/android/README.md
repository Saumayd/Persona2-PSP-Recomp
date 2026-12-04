# Persona 2 Android developer builds

The Android target uses SDLActivity and an ARM64 native library. It uses the
existing Persona 2 PSP runtime and the same generated AOT code as the desktop
profiles. Build each title separately so its writable files and settings use
their own app sandbox.

## Windows build host

Use the Android NDK, Android 35 SDK platform and build tools, CMake, Ninja,
Python, and a JDK on PATH. Use SDL3's matching Android library and Java
sources. See [SDL releases](https://github.com/libsdl-org/SDL/releases) and the
`INSTALL.md` in its Android distribution for unpacking the AAR into a CMake
prefix. A host `glslangValidator` enables the Vulkan shader build.

Select `p2is` or `p2ep`. Use the host recompiler to generate that profile's
C++ from the ELF prepared from your own dump. Pass an empty directory for a
build-only check with the stub.

```powershell
$profile = "p2is"
$build = "out/android-$profile"
$generated = "<absolute path to this title's generated C++>"
cmake -S . -B $build -G Ninja "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" `
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static `
    -DCMAKE_BUILD_TYPE=Release "-DPSPRECOMP_PROFILE=$profile" -DP2_ANDROID_APP=ON `
    "-D$($profile.ToUpperInvariant())_GENERATED_DIR=$generated" `
    "-DSDL3_DIR=$sdlPrefix/lib/cmake/SDL3" -DPSPRECOMP_BUILD_TESTS=OFF
cmake --build $build --target Yakumo -j2
```

Set `$ndk` to the NDK directory, `$sdlPrefix` to the unpacked SDL3 Android
prefix, and `$sdlSource` to the matching SDL source checkout. Package a
developer-signed APK with the installed SDK in `$sdk`.

```powershell
python profiles/p2_common/packaging/android/package_debug.py $profile `
    --native "$build/bin/libmain.so" --sdl-source "$sdlSource" `
    --sdl-library "$sdlPrefix/lib/arm64-v8a/libSDL3.so" `
    --android-jar "$sdk/platforms/android-35/android.jar" `
    --build-tools "$sdk/build-tools/35.0.1" --output "$build/$profile-dev.apk"
```

The package contains code and licenses. For a device run with generated game
code, prepare your own ISO and ELF on the desktop, then put them in the
debug APK's internal `files/game` directory using `adb shell run-as`.
This same folder holds the writable `ms0` tree. Keep the developer signing
key local if you want subsequent debug APKs to update that installation.

## Audio and cinematics

Run the media build from MSYS2 Bash on Windows using an LF source archive
of [FFmpeg 7.1.5](https://github.com/FFmpeg/FFmpeg/tree/n7.1.5).

```bash
bash profiles/p2_common/packaging/android/build_media.sh \
    "$ffmpegSource" "$ndkLlvmBin" out/android-media/build out/android-media/sdk
```

Set `$ndkLlvmBin` to the NDK's host-specific LLVM `bin` directory. Add
`-DP2_ANDROID_FFMPEG_ROOT=<absolute SDK prefix>` when configuring CMake.
When packaging, pass `--ffmpeg-prefix` with that same prefix and
`--ffmpeg-source` with the FFmpeg source directory so the APK includes the
decoders and license notice.

## Playing on Android

Use the on-screen D-pad and PSP buttons or a connected controller. Open
Settings to change video and audio options or hide the touch controls. Select
Vulkan or Software under Video, then close and relaunch the app to apply
the renderer change. If Vulkan cannot initialize, the game uses Software.
