// libFuzzer harness: hpx::threads::parse_affinity_options, the parser for the
// --hpx:bind / hpx.bind thread-binding spec (e.g. "thread:0-3=core:0-3.pu:0",
// "compact", "balanced", "numanode:0.core:all.pu:0"), mapping it onto the
// machine's hwloc topology. Counts are fixed so results do not depend on the
// input beyond the spec string.
#include <hpx/affinity/parse_affinity_options.hpp>
#include <hpx/modules/errors.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    std::string spec(reinterpret_cast<char const*>(data), size);
    std::vector<hpx::threads::mask_type> affinities(4);
    std::vector<std::size_t> num_pus;
    try
    {
        hpx::error_code ec;
        hpx::threads::parse_affinity_options(
            spec, affinities, 0, 4, 4, num_pus, false, ec);
    }
    catch (std::exception const&)
    {
        // hpx::exception reports a malformed spec
    }
    return 0;
}
