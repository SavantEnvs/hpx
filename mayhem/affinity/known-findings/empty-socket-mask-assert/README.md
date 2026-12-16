# affinity: a binding spec naming a socket the machine lacks trips `HPX_ASSERT(!socket_masks.empty())`

**Found by:** Mayhem, target `affinity`, run [#5](https://app.mayhem.security/savantenvs/hpx/affinity/5):
1 defect (CWE-20), `Assertion '!socket_masks.empty()' failed` at
`libs/core/affinity/src/parse_affinity_options.cpp:704`, in `decode_mappings`.

## Cause
The reproducer `crash-de78aaffd78df858` is the 14-byte spec `thread:0-3=s:2`. For a mapping like this,
`extract_socket_or_numanode_masks` (line 702) returns an empty list when the requested socket or NUMA
node does not exist on the machine. `decode_mappings` only asserts that the list is non-empty, then
passes it to `extract_core_affinities` (line 706).

## Impact
`--hpx:bind=thread:0-3=socket:N` with an out-of-range `N` aborts an HPX build that has assertions on,
at startup. In a release build `extract_core_affinities` loops over the empty list and adds no masks,
so those threads get no affinity mask and the user gets no error. Whether a given spec hits this
depends on the host's topology (the number of sockets and NUMA nodes hwloc reports).

## Fix (one line, upstream)
Replace the assert with an error:
`if (socket_masks.empty()) { HPX_THROWS_IF(ec, hpx::error::bad_parameter, "decode_mappings", "no such socket/numanode"); return; }`

## Reproduce
The whole input is the `--hpx:bind` spec string (`fuzz_affinity.cpp`).

    /mayhem/build/fuzz-harnesses/fuzz_affinity crash-de78aaffd78df858
    /mayhem/build/fuzz-harnesses/fuzz_affinity-standalone crash-de78aaffd78df858
