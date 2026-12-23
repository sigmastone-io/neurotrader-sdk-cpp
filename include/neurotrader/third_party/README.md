# Third-party code

Code of other projects that the SDK carries with it, unchanged. It is not formatted with the
rest of the sources.

| Folder | What | Version | Licence |
|---|---|---|---|
| `nlohmann/` | JSON for Modern C++, the single header | 3.12.0 | MIT, `nlohmann/LICENSE.MIT` |
| `boost-decimal/` | Boost.Decimal, the exact decimal type of a price or a quantity | 1.93.0 | Boost Software License 1.0, `boost-decimal/LICENSE_1_0.txt` |

The header's SHA-256 is `aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`, as
released at `https://github.com/nlohmann/json/releases/tag/v3.12.0`.

`boost-decimal/boost/` is the folder `include/boost/` of the archive
`https://github.com/boostorg/decimal/archive/refs/tags/boost-1.93.0.tar.gz`, whose SHA-256 is
`543efeee107842dfc23fbd2654af8aeeaaae20764f5cdeb9055b93f3320f8512`, and `LICENSE_1_0.txt` is the
file `LICENSE` of the same archive. The library is usable without the rest of Boost. Git's id of
the folder `include/boost` in that release is `cc0e5e517d4f57b7e4f6007c39fdf06a0e123d33`.
