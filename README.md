# Windows 7 mspaint for linux

![drawn image](professional.png)

*Drawn with the port itself: shapes, pencil, text and the art brushes.*

A Linux-native (C++20, Qt 6) port of Windows 7 Paint (`mspaint.exe` 6.1.7600.16385). Written clean-room: no Wine, no re-hosted Windows code. Behaviour is checked pixel for pixel against a real Windows 7 Paint running in a VM.

## Build and run

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64
cmake --build build -j8
./build/mspaint_native
```

A prebuilt `build/mspaint_native` is included in the repository.

## Microsoft assets are not included

The ribbon icons and art-brush strips are read at run time from your own copy of Windows 7's `mspaint.exe`. Put it at `win7mspaint/mspaint.exe` (in the working directory or a parent of the executable), or set `MSPAINT_EXE`. Without it the app still runs, but the ribbon icons and the textured art brushes are missing.

## Tests

```
QT_QPA_PLATFORM=offscreen ctest --test-dir build
```

Tests that compare against Windows 7 captures skip themselves when the captures are absent (they are not part of this repository).
