# serialization: archive-supplied collection count is trusted (unbounded allocation)

**Found by:** Mayhem, target `serialization`, run
[#5](https://app.mayhem.security/savantenvs/hpx/serialization/5): 15 defects, one root cause.
14 of them are CWE-789 *Memory Allocation with Excessive Size Value*. The 15th is a UBSan
float-cast-overflow inside `std::unordered_map::reserve`, reached by the same path.

## Cause
The `input_archive` loaders read a `uint64` element count from the buffer. They then size the
container to that count before reading any element, and never compare it with the bytes left in the
archive:

- `libs/core/serialization/include/hpx/serialization/string.hpp:36`: `s.resize(count)`
- `libs/core/serialization/include/hpx/serialization/vector.hpp:90`: `v.resize(count)` (bitwise path)
- `libs/core/serialization/include/hpx/serialization/detail/serialize_collection.hpp:38`:
  `reserve_if_container(collection, size)`, called from `detail::load_collection` (vectors of
  non-trivial types, deque, unordered_map/set, ...)

`detail::to_size` (`detail/to_size.hpp`) rejects only values that don't fit in `size_t`. On a 64-bit
host it rejects nothing.

## Impact
A parcel or checkpoint of a few bytes can make the receiver try to allocate up to 2^64 bytes. The
result is `std::bad_alloc` / `length_error` or the OOM killer: a remote denial of service on any
locality that deserializes untrusted parcels. ASan reports the request as an allocation-size-too-big
abort.

## Fix (one line, upstream)
Before sizing, reject a count larger than what the archive can still hold. In each loader:
`if (count > ar.bytes_left() / sizeof(value_type)) HPX_THROW_EXCEPTION(hpx::error::serialization_error, ...);`
For element types of unknown wire size, compare against `bytes_left()` and grow while reading instead
of calling `reserve`.

## Effect on fuzzing
Until upstream bounds the count, this target fuzzes little beyond the size prefix. The fuzzer hits
this bug within about 4000 executions, so the run is bound by crashes and restarts: 53 exec/s and
1347 edges at `9271bd4`.

- `-malloc_limit_mb=256` in the Mayhemfile does not help. Most sizes are above ASan's maximum
  allocation, so ASan aborts before libFuzzer's malloc limit applies.
- An input filter that skipped large counts would hide this finding, so the harness has none.
- If `allocator_may_return_null=1` were ever allowed for this target, the harness's existing
  `catch (std::exception const&)` would let the parser continue past the `bad_alloc` and reach the
  element decoders.

## Reproduce
Byte 0 selects the type (`fuzz_serialization.cpp`, `sel % 14`); the rest is the archive buffer.

    /mayhem/build/fuzz-harnesses/fuzz_serialization crash-<sha>
    /mayhem/build/fuzz-harnesses/fuzz_serialization-standalone crash-<sha>

Each file is the example input of one Mayhem defect:

| file | first project frame | report |
|---|---|---|
| `crash-fd9ea91341977ea9`, `crash-f62d4877d74a9013` | `string.hpp:36` | out-of-memory / allocation-size-too-big |
| `crash-39f7a9d48855fb0e`, `crash-66bfc66f1c43f965`, `crash-722ddcaf99db8db9`, `crash-19391f7bad6d1563` | `vector.hpp:90` | out-of-memory / allocation-size-too-big |
| `crash-d9f2e700a35123c7` | `serialize_collection.hpp:38` (unordered_map `reserve`) | UBSan float-cast-overflow in `_Hashtable::rehash` |
| the other 8 | `serialize_collection.hpp:38` | out-of-memory / allocation-size-too-big |
