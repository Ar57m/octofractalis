

<div align="center">
  <img src="https://github.com/user-attachments/assets/6a681bfb-1f57-4a78-b437-2895dbd4ac5f" height="128" alt="Octo Fractalis Logo"/>



  <h1>Octo Fractalis</h1>
  <p>
    High-dimensional fractal viewer for Complex, Quaternion, and Octonion spaces
  </p>
</div>

---

## ✨ Overview

**Octo Fractalis** is a C++20 fractal explorer designed for exploring Mandelbrot and Julia sets across multiple number systems:

- Complex (2D)
- Quaternion (4D)
- Octonion (8D)

Tested on:
- Linux (Ubuntu)
- Android (CLI mode on Termux)

---

## 🚀 Features

- Custom equations with mathematical operators and functions.
- Mandelbrot, Julia, Buddhabrot, Flame (light) and IFS rendering.
- FP32, FP64 and 128/256/512-bit fractional fixed-point precision.
- Multithreaded CPU rendering with OpenMP.
- Interactive viewer, command-line renderer and hypercomplex calculator.
- Custom palettes, progressive previews and PNG export with embedded parameters.

---

## 🖼️ Preview

### User Interface

<div align="center">
  <img width="800" alt="Octo Fractalis interface" src="https://github.com/user-attachments/assets/6df03f20-aae6-49ac-b1f2-ef1161ecca87" />
</div>

### Fractal Examples

<div align="center">

| Mandelbrot | Buddhabrot |
|:---:|:---:|
| <img src="https://github.com/user-attachments/assets/db3df0e4-69dc-4fc8-9fb3-00f4e6a8d408" width="360"/> | <img src="https://github.com/user-attachments/assets/6b60766a-45e1-47ff-8575-6d2b2650a929" width="360"/> |
| `z*z+c` | `z*z+c` |
| **Light Flame** | **IFS** |
| <img src="https://github.com/user-attachments/assets/1751ceec-be6c-4569-8276-52e4b84c26b9" width="360"/> | <img src="https://github.com/user-attachments/assets/8d1f87af-7cd2-48a2-b9d2-d7c091c375dc" width="360"/> |
| `sin(z*z)+c` | `default IFS preset` |

</div>

---

## 📥 Downloads

Download the latest build from [GitHub Releases](https://github.com/Ar57m/octofractalis/releases).

- Windows x64: `.zip`
- Linux x64: `.tar.gz`

Extract the entire archive and run `octofractalis.exe` on Windows or `./octofractalis` on Linux. Keep the included resource folders.

## 🔧 Building from source

Requires a C++20 compiler, CMake 3.21+ and Git. OpenMP is optional. SDL3 and Dear ImGui are required only for the graphical viewer and can be fetched automatically.

```sh
git clone https://github.com/Ar57m/octofractalis
cd octofractalis
```

### Linux

```sh
sudo apt install build-essential cmake git
bash build.sh
```

For the graphical viewer, install the [SDL3 build dependencies](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies) if needed.

### Windows

Run from a Visual Studio Developer Command Prompt with C++ build tools, CMake and Git installed:

```bat
build.bat
```

### Android (Termux)

```sh
pkg install clang cmake make git
bash build.sh --cli
```

### Build options

| Option | Description |
| --- | --- |
| `--portable` | Baseline CPU compatibility (default) |
| `--native` | Optimize for the build machine's CPU |
| `--cli` | Build without the graphical viewer |
| `--package` | Create a release archive in `dist/` |
| `--offline` | Disable automatic dependency downloads |

Portable builds target the same architecture without machine-specific CPU tuning. Linux binaries still require a compatible system C library. Native builds may not run on older CPUs.

### Windows cross-build from Linux

```sh
sudo apt install cmake ninja-build git gcc-mingw-w64-x86-64-posix g++-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64
bash build-windows.sh
```

## ▶️ Usage

Executables built from source are located under `build/<preset>/bin`. On Windows, use the corresponding `.exe` files.

From an extracted release directory:

```sh
./octofractalis
./octofractalis-cli --preset mandelbrot
./octofractalis-cli --help
./octofractalis-calculator
```

The viewer includes presets and an expression guide. Saved JSON files and PNG images containing fractal parameters can be loaded again.

The calculator supports all three number spaces and five precision modes. Use `:full` or `:scientific` to change the display format, and `exit` to quit. Use `--plain` if your terminal does not support interactive editing.

See the [Expression Reference](EXPRESSION_REFERENCE.md) for supported syntax and functions.

**Note:** IFS and adaptive sampling require FP32 or FP64. Fixed-point precision is available for escape-time, Buddhabrot and Flame (light) rendering, with uniform world sampling instead of adaptive sampling in fixed-point Buddhabrot.

## 💸 Support

If you find this project useful:

`0x190ac445974a989a87dd223f212a76ca0090c804`

## License

[GPL-3.0](LICENSE)
