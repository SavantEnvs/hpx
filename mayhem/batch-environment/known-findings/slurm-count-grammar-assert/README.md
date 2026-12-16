# batch-environment: SLURM `N(xM)` count lists are asserted, not validated

**Found by:** Mayhem, target `batch-environment`, run
[#3](https://app.mayhem.security/savantenvs/hpx/batch-environment/3): 6 defects, one root cause
(CWE-20). All six are `HPX_ASSERT` failures in
`libs/core/batch_environments/src/detail/slurm_environment.cpp`.

## Cause
`retrieve_number_of_tasks` (`SLURM_STEP_TASKS_PER_NODE`) and `retrieve_number_of_threads`
(`SLURM_JOB_CPUS_PER_NODE`) split the value on `,` and parse each token as `N` or `N(xM)`. They only
*assert* the token's shape; they never check it:

| failed assert | line(s) | reproducer |
|---|---|---|
| `token[paren_pos + 1] == 'x'` (e.g. `16(...` or `32(4`) | 249, 339 | `crash-6b3cd2ebe5730224`, `crash-62003a2f5c31e609` |
| `token[token.size() - 1] == ')'` | 250, 340 | `crash-ff27fdd694a53c8f`, `crash-0592cbce44343f2a` |
| `num_tasks_` (no token reached `SLURM_NODEID`) | 268 | `crash-4e1ac5e25655d63c` |
| `num_threads_` | 358 | `crash-85e5d3708bb0d795` |

## Impact
With assertions on, as in the fuzz build, a malformed environment aborts HPX at startup. In a release
build the asserts are gone:

- `token.substr(paren_pos + 2, end - begin)` parses whatever follows the `(`. That gives a wrong count,
  or an exception from `substr` / `from_string`.
- When no token covers the node id, `num_tasks_` stays 0, and `retrieve_number_of_threads` divides by
  it at line 352 (`... / num_tasks_`): SIGFPE.

The values come from the batch system, so the trigger is a misconfigured or hostile job environment.

## Fix (one line, upstream)
Replace the asserts with checks that throw, e.g.
`if (paren_pos + 2 >= token.size() || token[paren_pos + 1] != 'x' || token.back() != ')') HPX_THROW_EXCEPTION(hpx::error::bad_parameter, ...);`
Fall back to `num_tasks_ = 1` / `num_threads_ = 1` instead of asserting that they are non-zero.

## Reproduce
Input layout (`fuzz_batch_env.cpp`): bit 0 of byte 0 selects SLURM (0) or PBS (1). The SLURM fields
follow, NUL-separated: `NODELIST \0 TASKS_PER_NODE \0 JOB_CPUS_PER_NODE \0 NODEID \0 PROCID \0 STEP_NUM_TASKS`.
The harness exports them as environment variables before it builds the `batch_environment`.

    /mayhem/build/fuzz-harnesses/fuzz_batch_env crash-<sha>
    /mayhem/build/fuzz-harnesses/fuzz_batch_env-standalone crash-<sha>
