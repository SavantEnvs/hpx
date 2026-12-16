// libFuzzer harness: HPX's small pattern parsers that take user strings from
// the command line / configuration: parse_sed_expression (s/search/replace/,
// used e.g. for --hpx:print-counter-format renames) and regex_from_pattern
// (glob -> regex conversion used for counter / option name matching).
// The input is split at the first NUL: expression, then glob pattern.
#include <hpx/modules/errors.hpp>
#include <hpx/util/regex_from_pattern.hpp>
#include <hpx/util/sed_transform.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    std::string in(reinterpret_cast<char const*>(data), size);
    std::string expr = in, pattern = in;
    auto nul = in.find('\0');
    if (nul != std::string::npos)
    {
        expr = in.substr(0, nul);
        pattern = in.substr(nul + 1);
    }
    std::string search, replace;
    (void) hpx::util::parse_sed_expression(expr, search, replace);
    try
    {
        hpx::error_code ec;
        (void) hpx::util::regex_from_pattern(pattern, ec);
    }
    catch (std::exception const&)
    {
    }
    return 0;
}
