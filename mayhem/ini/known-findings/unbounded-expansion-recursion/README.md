# ini: unbounded recursion in `${..}` / `$[..]` expansion (stack overflow)

**Found by:** Mayhem, target `ini`, runs [#5](https://app.mayhem.security/savantenvs/hpx/ini/5)
(7 defects) and [#7](https://app.mayhem.security/savantenvs/hpx/ini/7) (9 defects), one root cause
(CWE-400). Every report is a stack exhaustion. The backtraces are 300+
frames of `section::expand`, `expand_bracket`, `expand_brace` and `get_entry` calling each other. The
top frame differs (`replace_substr`, `string_util::split`, `find_next`, ...) only because the stack
runs out at a different point each time.

## Cause
`section::expand` (`libs/core/ini/src/ini.cpp:899`) calls `expand_bracket` (`ini.cpp:909`).
`expand_bracket` first calls `expand` again on the same string (`ini.cpp:923`), then
`root_->get_entry(...)` (`ini.cpp:937`), which expands the referenced entry's value in turn. Nothing
tracks which keys are being expanded or limits the depth. An entry that refers to itself
(`a = $[a]`), a cycle of entries, or a long nesting of `$[` / `${` therefore recurses until the stack
overflows.

## Impact
Any INI text HPX reads (`hpx.ini`, `--hpx:ini=...`, `--hpx:config=...`) can crash the process at
startup with a stack overflow: a local denial of service. Nothing is corrupted beyond the guard page.

## Fix (one line, upstream)
Pass a depth counter (or the set of keys being expanded) through `expand`, `expand_bracket` and
`expand_brace`, and throw an `hpx::exception` once it passes a small limit, e.g. 64.

## Reproduce
The whole input is INI text, split into lines (`fuzz_ini.cpp`).

    /mayhem/build/fuzz-harnesses/fuzz_ini crash-<sha>
    /mayhem/build/fuzz-harnesses/fuzz_ini-standalone crash-<sha>

Each file is the example input Mayhem saved for one defect: the 7 of run #5 plus the 6 example inputs of
run #7 that run #5 did not have (run #7's other 3 examples, `23c93a22…`, `68c3b7ec…`, `6ab9a2fb…`, are
already here), 13 files in all. `crash-23c93a2298033f66` (61 bytes) is the smallest.
