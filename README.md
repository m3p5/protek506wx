# Protek 506 DMM Logger — wxWidgets C++ GUI

A cross-platform desktop application to read, display, and log data
from the **Protek 506 Digital Multimeter** via its RS-232C serial interface.

![Protek 506](./References/protek_506.jpg)

Built with **C++ 17** and **wxWidgets 3.2+** (including 3.4).

---

## Features

- Large live reading display with colour-coded values
- Configurable polling interval (250–60,000 ms)
- CSV logging with automatic header; appends to existing files
- Scrollable reading log table (last 5,000 rows kept in memory)
- Cross-platform: **macOS**, **Windows 11**, **Linux**

---

## Screenshots

![Protek 506 on macOS](./screenshots/Protek506Logger-macOS.png)
![Protek 506 Logger on Linux](./screenshots/Protek506Logger-Linux.png)

---

## Current Release

- Version 1.6.0

---

## Meter Setup

Prerequisite steps for displaying/logging DMM readings:

1. Connect the DB-9 RS-232 cable (or USB-serial adapter).
2. Power on the Protek 506.
3. Press **MENU** until the **RS232** annunciator blinks.
4. Press **Enter** (↵) to activate RS232 mode.

The **RS232** annunciator should remain ON, and the **RX** and **TX** annunciators should flash as data is read from the DMM.

> **Windows physical RS-232:** You may need a **null-modem** (crossover)
> cable if using the PC's native COM port directly.

---

## CSV Log Format

```text
date,time,mode,reading,units,raw
2025-07-01,14:32:01.3,DC,12.34,V,DC 12.34 V
2025-07-01,14:32:01.5,DC,12.35,V,DC 12.35 V
```

The log file is opened in **append** mode; the header row is written
only when the file is new or empty.  New files start with a UTF-8 BOM
so spreadsheet programs display `°` and `Ω` correctly.  The default
path is `Protek-506-log.csv` in the user's Documents folder.

Settings are stored in `Protek506Logger.ini` under the platform config
directory (`~/.config/Protek506Logger/` on Linux).

---

## Project Structure

```text
protek506wx/
├── ChangeLog               # Version history
├── CMakeLists.txt          # Top-level build script
├── LICENSE                 # Software license description
├── README.md               # This file
├── References/
│   ├── Protek_506_Manual.pdf       # Manual for Protek 506 DMM
│   └── protek_506.jpg              # Picture of a Protek 506
├── resources/
│   ├── protek506.ico       # Windows application icon
│   ├── protek506.icns      # macOS application icon
│   └── win32.rc.in         # Windows resource template
├── screenshots/
│   ├── Protek506Logger-Linux.png
│   └── Protek506Logger-macOS.png
├── src/
│   ├── App.h / App.cpp         # wxApp entry point
│   ├── MainFrame.h / .cpp      # Main application window
│   ├── ReaderThread.h / .cpp   # Background serial-polling thread
│   ├── DmmParser.h / .cpp      # Parses Protek 506 ASCII data format
│   ├── CsvLogger.h / .cpp      # CSV file writer
│   ├── StatsModel.h / .cpp     # MAX/AVG/MIN accumulation
│   ├── Timestamp.h / .cpp      # Single-clock date/time stamps
│   ├── Events.h                # Typed reader-thread events
│   └── SerialPort.h / .cpp     # Cross-platform RS-232 wrapper
└── tests/
    └── test_main.cpp           # Parser, CSV, and stats unit tests
```

---

## Dependencies

| Dependency   | Version | Notes                         |
|--------------|---------|-------------------------------|
| CMake        | ≥ 3.16  | Build system                  |
| wxWidgets    | ≥ 3.2   | GUI framework (3.2 and 3.4)   |
| C++ compiler | C++17   | GCC 9+, Clang 10+, MSVC 2019+ |

No external serial library is required — the app uses native OS APIs
(Win32 on Windows, POSIX termios on macOS/Linux).

---

## Building

### macOS

```bash
# Install dependencies (Homebrew)
brew install cmake wxwidgets

# Clone / download the source, then:
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.logicalcpu)

# Run unit tests
ctest --output-on-failure

# Run
open Protek506Logger.app
```

The default macOS deployment target is **15.0**. Override it with
`-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0` (or another version) if needed.

> If Xcode command-line tools are installed but you prefer a Makefile build,
> add `-G "Unix Makefiles"` to the cmake invocation.

#### macOS Xcode project

```bash
mkdir build-xcode && cd build-xcode
cmake .. -G Xcode
open Protek506Logger.xcodeproj
```

---

### Linux (Debian / Ubuntu)

```bash
# Install dependencies
sudo apt-get update
sudo apt-get install -y cmake build-essential \
    libwxgtk3.2-dev        # or libwxgtk3.0-gtk3-dev on older distros

mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
ctest --output-on-failure
./Protek506Logger
```

#### Fedora / RHEL / Rocky

```bash
sudo dnf install cmake gcc-c++ wxGTK-devel
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
./Protek506Logger
```

#### Serial port permissions (Linux)

On most Linux distributions, the user must be in the `dialout` group
to access serial devices:

```bash
sudo usermod -aG dialout $USER
# Log out and back in for the change to take effect
```

---

### Microsoft Windows 11

#### Prerequisites

- **Visual Studio 2022** (Community or better) with the
  *Desktop development with C++* workload, **or** MinGW-w64 + MSYS2.
- **CMake** ≥ 3.16 (included in Visual Studio, or install from cmake.org).
- **wxWidgets** ≥ 3.2 — see below.

#### Building wxWidgets (if not using a binary release)

```cmd
# In the wxWidgets source directory:
mkdir build-wx && cd build-wx
cmake .. -G "Visual Studio 17 2022" -A x64 ^
      -DwxBUILD_SHARED=OFF
cmake --build . --config Release
cmake --install . --prefix C:\wx32
```

Then point CMake at that install, for example:

```cmd
cmake -B build -DwxWidgets_ROOT_DIR=C:\wx32 -DwxWidgets_LIB_DIR=C:\wx32\lib\vc_x64_lib
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build\Release\Protek506Logger.exe
```

If you use vcpkg:

```cmd
vcpkg install wxwidgets:x64-windows
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
```

Or with MSYS2 / MinGW:

```bash
pacman -S mingw-w64-x86_64-cmake mingw-w64-x86_64-wxwidgets3.2-msw
mkdir build && cd build
cmake .. -G "MSYS Makefiles" -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
./Protek506Logger.exe
```

---

## Troubleshooting

| Symptom                    | Likely cause                                    |
| -------------------------- | ----------------------------------------------- |
| No ports listed            | Driver not installed; try re-plugging adapter   |
| "Cannot open port"         | Wrong port selected; port in use by another app |
| "----" displayed, no data  | RS232 mode not enabled on meter                 |
| Garbled readings           | Confirm 1200 baud, 7N2 in OS settings           |
| Linux: permission denied   | User not in `dialout` group                     |
| Windows: null-modem needed | Using PC's native COM port with straight cable  |

---

## License

Released under the MIT License. See LICENSE file for details.
