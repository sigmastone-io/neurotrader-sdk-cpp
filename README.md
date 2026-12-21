# Neurotrader SDK for C++

The C++ library for writing Neurotrader algorithms. An algorithm written with it runs in two
forms from one source: as a plugin, a dynamic library that Neurotrader loads, and as a
standalone program that Neurotrader reaches over the network.

The SDK is under construction and has no release yet. So far it holds the lowest layer: the
binary records and frames that a step carries across the plugin boundary, tested against the
frames that the Rust SDK recorded. The classes an author writes against come next.

## Requirements

- A C++20 compiler: Visual Studio 2022 or later, g++ 11 or later, or Apple clang.
- CMake 3.22 or later.

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The tests need two more libraries, doctest and nlohmann/json. CMake downloads one header of
each into the build folder and checks it against a checksum.

On Windows, Visual Studio does not put its CMake on the path. Run the commands in a
"Developer PowerShell for VS", or open the folder in Visual Studio.

## Code style

The sources are formatted with clang-format 22, in the LLVM style with lines of up to 100
columns (`.clang-format`). The output of clang-format differs between major versions, so use
version 22. Where CMake finds clang-format, it offers two targets:

```bash
cmake --build build --target format        # rewrite the sources
cmake --build build --target format-check  # fail if a source is not formatted
```

Functions, variables and namespaces are written in `snake_case`, and types in `PascalCase`.

## Layout

| Path | Contents |
|---|---|
| `include/neurotrader/abi/` | The records and frames of the plugin boundary |
| `tests/` | The tests |
| `tests/frames/` | Frames recorded by the Rust SDK, which the tests compare against |
| `cmake/` | The formatting targets |

## Licence

The SDK is licensed under the Mozilla Public License 2.0. See `LICENSE`.
