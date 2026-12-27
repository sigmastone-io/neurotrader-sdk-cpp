# Contributing to the Neurotrader SDK for C++

This page says how you can take part in the development of the SDK. At present that means issues.
We read every issue, and we do not yet merge pull requests from outside Sigmastone. The page also
records the rules that every change to this repository follows and the checks that a change must
pass, so that a proposal can be exact about what it asks for. The last section says what belongs in
the SDK and what does not.

## Issues

An issue is the way to propose a change. Open one at
<https://github.com/sigmastone-io/neurotrader-sdk-cpp/issues> when you find a defect, when the
documentation leaves a question open, or when an algorithm of yours needs something that the SDK
does not offer.

For a defect, we need enough to see the problem ourselves. Name the commit of the SDK that you
built with, your compiler and its version, the version of CMake and your operating system. Add the
smallest algorithm that shows the problem, and say what you expected and what happened instead.
Say also in which form the algorithm ran, as a plugin or as a program of its own, and name the
version of Neurotrader that ran it.

For a proposal, describe the algorithm or the situation that needs the change before you describe
the change itself. The SDK is the contract between every algorithm in C++ and the application, so
we add to it only what an author cannot do without, and the situation is what lets us judge that.

Do not report a security problem in an issue, because an issue is public before a fix exists.
[SECURITY.md](SECURITY.md) describes how to report one in private. A question about the
application itself goes to support@sigmastone.io.

## Pull requests

We do not merge pull requests from outside Sigmastone at present, because the terms on which we
take code from other authors are not decided yet. The workflows of this repository also start only
on a push to it, so a pull request from a fork gets no checks. If you have found the cause of a
defect, or you know how a change should look, describe it in an issue. We then make the change
ourselves and name the issue in the commit. This section will change when the terms are decided.

## Rules of a change

The rules of this section hold for every change that we make. They will hold for contributions
from outside once pull requests are open.

A change is made on a branch that starts from `dev`, and it reaches `dev` through a pull request.
`dev` is the default branch and the only one that lasts.

The first line of a commit message says what the commit does, as a sentence without a full stop,
for example "Silence the note of g++ about passing a 256-bit number". A message is written in
ASCII. It therefore uses the hyphen and straight quotes, and no typographic dashes. Each commit has
one author and is signed off with `git commit -s`, which adds a `Signed-off-by` line with the name
and the address of the author. A commit carries no `Co-Authored-By` line.

Every source file starts with two SPDX lines, which name Sigmastone OÜ as the holder of the
copyright and MPL-2.0 as the licence. A new file gets the same two lines. The two folders named
`third_party` hold the code of other projects, each under its own licence, and their files are
never changed here.

## Checks

A change must build without a warning, pass the tests and pass the format check. The following
commands do the three. Run them in the folder of the repository.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNEUROTRADER_SDK_WARNINGS_AS_ERRORS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --build build --target format-check
```

The option `NEUROTRADER_SDK_WARNINGS_AS_ERRORS` makes the build fail on a warning. The last
command exists only where CMake found clang-format when it configured the build. The check needs
clang-format 22, because the output of clang-format differs between major versions.
`cmake --build build --target format` rewrites the sources.

On Windows, run the commands in a "Developer PowerShell for VS". The format check hands every
source file to clang-format in one command, and Windows limits the length of a command. Keep the
repository in a folder with a short path there, such as `C:\src\neurotrader-sdk-cpp`, or the check
fails with the message "The system cannot execute the specified program".

The workflow `.github/workflows/ci.yml` builds and tests every push to this repository, on Linux
with g++ 11 and with Clang, on Windows with Visual Studio, and on macOS with Apple Clang. The
format is checked on Linux. The workflow also builds the small project in `tests/consumer` from
the release archive and from an installed SDK, which are the two ways in which a project of an
author uses the SDK.

The folder `tests/frames/` holds payloads of the plugin boundary that were recorded by the Rust
SDK, [neurotrader-sdk](https://github.com/sigmastone-io/neurotrader-sdk). The files are copies and
are never edited here. A change to a record starts in the Rust SDK. The files are then copied
again, and `tests/frames/README.md` names the commit that they came from. The same holds for
`tests/frames/rules.json`, which a script of the Rust SDK writes.

## Code style

The sources are formatted by clang-format 22 in the LLVM style, with lines of up to 100 columns.
Functions, variables, namespaces and enumerators are written in `snake_case`, and types in
`PascalCase`.

The SDK is written in C++20 as g++ 11 implements it, and it is built with CMake 3.22, the versions
of Ubuntu 22.04. A change does not use a part of the language or of the library that these
versions lack. `std::format` is one such part.

## Scope

The SDK holds what the author of an algorithm needs, and nothing of the application. Brokers, the
simulation of orders, market data and the storage of results belong to Neurotrader. A proposal to
add one of them here will be declined.

The three SDKs of Neurotrader, for Rust, Python and C++, answer the same question with the same
result. The operations on the rules of an instrument have the same names and the same definitions
in all of them, and the recorded files of `tests/frames/` hold them to that. A proposal that
changes the result of such an operation is a proposal for all three SDKs and belongs in an issue
of the Rust SDK.

The file `src/plugin.cpp` and the headers in `include/neurotrader/abi/` are the boundary between a
plugin and Neurotrader. A change to the six exported functions or to the layout of a record has to
be made in Neurotrader at the same time, so it is made only together with a release of
Neurotrader.

The SDK is distributed as source, through `FetchContent` of CMake, and it is compiled together
with the plugin. Packages for vcpkg or Conan are not part of this repository at present.
