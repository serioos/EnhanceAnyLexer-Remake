# EnhanceAnyLexer v2.0.1 (High-Performance C++20 Rewrite)

A ground-up C++20 remake of the **EnhanceAnyLexer** Notepad++ plugin, redesigned for maximum throughput, zero garbage-collector pauses, incremental viewport styling, and 100% compatibility with existing `EnhanceAnyLexerConfig.ini` configurations.

## Key Performance & Architectural Overhauls

1. **Zero-GC Native C++20 Core**: Replaces V + embedded Boehm GC with zero-allocation hot paths, RAII, LTO-compiled C++20, and reusable scratch buffers. The stripped 64-bit Windows DLL (`prebuilt/x64/EnhanceAnyLexer.dll`) is ~230 KB and depends only on standard Windows system DLLs (`KERNEL32.dll`, `USER32.dll`, `msvcrt.dll`).
2. **Smart `SCN_UPDATEUI` Filtering & Incremental Viewport Delta Styling**:
   - Pure caret/selection moves (`SC_UPDATE_SELECTION`) and horizontal scrolls (`SC_UPDATE_H_SCROLL`) are skipped in O(1) when the visible viewport is already styled.
   - Smooth vertical scrolling (`SC_UPDATE_V_SCROLL`) without document edits styles **only the newly exposed delta lines** (when no multi-line regexes/offset could span seams) and retains the union of styled ranges so scrolling back is zero-cost.
3. **Zero-Copy Direct-Memory Fast Scanner (`fast_path=1`)**:
   - At config load time, rules are automatically classified into `Literal` (plain ASCII strings), `WordList` (`\bword\b` / `\b(w1|w2|...)\b`), or `ScintillaRegex` (full Boost.Regex fallback for `\K`, lookbehinds, quantifiers, character classes, and Unicode).
   - Contiguous `WordList` rules are merged into a single-pass O(1) flat open-addressed hash table, scanning Scintilla's contiguous `SCI_GETRANGEPOINTER` buffer directly in memory with bitmask length/first-character rejection and zero heap allocations (over **50× faster** than `std::regex` in the included 120-line viewport microbenchmark).
   - Config-file color highlighting (`EnhanceAnyLexerConfig.ini`) also runs in a single linear O(N) C++ pass instead of invoking Boost.Regex on every UI update.
4. **O(1) 256-Bit `StyleMask` Bitset**:
   - Replaces per-match linear scans over `excluded_styles` and `whitelist_styles` with a precomputed 32-byte bitmask (`(~excluded) | whitelist`), turning every style check into a single bit test (~0.65 ns) and skipping `SCI_GETSTYLEAT` altogether when all styles are allowed.
5. **Batched Scintilla Direct Calls**:
   - Hoists `SCI_SETINDICATORCURRENT`, `SCI_SETSEARCHFLAGS`, and `SCI_SETINDICATORVALUE` out of the per-match inner loop, cutting Scintilla direct calls nearly in half.
   - Eliminates deep-copying `Lexer` structs on tab switches (stores non-owning `const LexerConfig*` per view via zero-allocation transparent map lookup).

## Bugs Fixed from v1.4.1

- **Zero-length regex infinite loop hang**: Patterns such as `a*` or `\b` now safely advance via `SCI_POSITIONAFTER` (UTF-8 safe) instead of freezing Notepad++.
- **Broken visible-line coordinate mixing**: `get_visible_range()` now uses `SCI_DOCLINEFROMVISIBLE` cleanly and clamps to `[0, line_count - 1]`.
- **Unused `indicator_id + 1` stomping**: Stopped overwriting `indicator_id + 1` when only 1 indicator was allocated via `NPPM_ALLOCATEINDICATOR`.
- **Live regex preview & error annotations**: Fixed `[whitelist]` parsing during live editing, stripped trailing CRLF/LF before previewing, fixed `SCI_GETBOOSTREGEXERRMSG` to query the target view (where the search actually ran), and bounded live preview clearing/scanning to the visible viewport ±200 lines so huge files never freeze.
- **`use_rgb_format=1` consistency**: Converts user-specified `regex_error_color` (and supports `#rrggbb` and `#rgb` shorthand) without corrupting the built-in BGR default.
- **Strict INI section scoping & duplicate section merging**: Global keys are only parsed inside `[global]`, duplicate `[language]` sections merge cleanly without losing rules, UTF-8 BOMs and CRLF/tabs are handled cleanly, and empty `excluded_styles` no longer injects style `0`.
- **Per-view config tracking & instant re-enable**: Split-view config editing tracks `is_config_file` case-insensitively per view, and re-enabling the plugin via the menu immediately restyles visible views.

## Installation (Windows x64)

Copy `prebuilt/x64/EnhanceAnyLexer.dll` into:
```
<Notepad++>\plugins\EnhanceAnyLexer\EnhanceAnyLexer.dll
```
Restart Notepad++. Existing `EnhanceAnyLexerConfig.ini` files work without modification.

## New Optional `[global]` Settings

```ini
[global]
; Enable direct-memory fast scanner for literal and word-list patterns (1=on, 0=off)
fast_path=1
; Optional maximum document size in bytes to enhance (0 = unlimited)
max_file_size=0
```

## Building & Testing

```bash
# Run unit & integration tests (Linux / MinGW)
make test

# Run microbenchmarks
make bench

# Cross-compile 64-bit Windows DLL with MinGW-w64
make dll

# Or build with CMake (MSVC / MinGW / Linux)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## License

MIT License (see `LICENSE`).
