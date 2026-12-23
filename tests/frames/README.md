# Recorded frames

One payload of each binary kind that crosses the plugin boundary, recorded by the Rust SDK
(`neurotrader-sdk`, `tests/frames.rs`, commit `c90cb57`). Each `<name>.bin` holds the bytes
exactly as they cross, and `<name>.json` beside it says what they mean.

Two spellings in the JSON: a number that JSON has no word for is the string `"NaN"`,
`"Infinity"` or `"-Infinity"`, and an id is its UUID, with `null` for the all-zero id that
means there is none. An exact amount is text with its places, such as `"50600.00"`, and `null`
where the record has none.

The files are copies. After a change to a record in the Rust SDK, copy them again and name
the new commit here. Do not edit them by hand.

`rules.json` is another kind of file: 136 cases of the operations on the rules of an
instrument, each with its answer as text or its refusal (commit `f253fd4`). A script in the
Rust SDK, `frames/rules.py`, writes it from the definitions of the operations. The Rust and
Python packages test against the same file, and `tests/rules_reference.cpp` reads it here.
