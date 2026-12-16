# program-options: a `[]` section header reads before an empty string (heap-buffer-overflow)

**Found by:** Mayhem, target `program-options`, run
[#5](https://app.mayhem.security/savantenvs/hpx/program-options/5): 2 defects, one root cause
(CWE-125). Both are an ASan heap-buffer-overflow READ at
`libs/core/program_options/src/config_file.cpp:97`.

## Cause
`common_config_file_iterator::get()` handles a section line `[name]` like this:

    m_prefix = s.substr(1, s.size() - 2);
    if (*m_prefix.rbegin() != '.')   // line 97
        m_prefix += '.';

For the line `[]`, `m_prefix` is empty, and `*m_prefix.rbegin()` reads the byte before the string's
buffer.

## Impact
A config file (`parse_config_file`, e.g. via `--hpx:options-file`) with a `[]` line makes HPX read one
byte out of bounds. This is undefined behaviour, and the byte read decides whether a `.` is appended to
the prefix. It is unlikely to be exploitable beyond that.

## Fix (one line, upstream)
`if (!m_prefix.empty() && m_prefix.back() != '.') m_prefix += '.';` (or reject an empty section name).

## Reproduce
In `fuzz_program_options.cpp` an even first byte selects `parse_config_file` on the rest of the input.
Both reproducers start with an even byte.

    /mayhem/build/fuzz-harnesses/fuzz_program_options crash-1e6d3444f9a20bd6
    /mayhem/build/fuzz-harnesses/fuzz_program_options-standalone crash-1e6d3444f9a20bd6
