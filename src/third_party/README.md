# Third-party code

Code of another project that the sources of the SDK use, unchanged. It is not formatted with
the rest of the sources, and no header of the SDK includes it, so an algorithm never sees it.

| Folder | What | Version | Licence |
|---|---|---|---|
| `httplib/` | cpp-httplib, the single header | 0.72.0 | MIT, `httplib/LICENSE` |

The header's SHA-256 is `f80415b523826eba32ce12cbcea998e90b0af70074216335baa1b61c677e5ed6`, as
tagged at `https://github.com/yhirose/cpp-httplib/tree/v0.72.0`.

Only `src/server.cpp` and the tests of the server include it, through `src/httplib.hpp`.
