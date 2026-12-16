// libFuzzer harness: hpx::util::section (HPX's INI configuration parser,
// used for hpx.ini files, --hpx:ini and --hpx:config) on untrusted text.
#include <hpx/modules/errors.hpp>
#include <hpx/modules/ini.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <sstream>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    std::string text(reinterpret_cast<char const*>(data), size);
    std::vector<std::string> lines;
    std::string line;
    std::istringstream is(text);
    while (std::getline(is, line))
        lines.push_back(line);

    try
    {
        hpx::util::section sec;
        sec.parse("<fuzz>", lines, false, true, true);
        std::ostringstream out;
        sec.dump(0, out);
        // look up entries/sections named by the input itself, which runs the
        // ${...} / $[...] expansion on their values
        for (auto const& e : sec.get_entries())
            (void) sec.get_entry(e.first, "");
        for (auto const& s : sec.get_sections())
        {
            for (auto const& e : s.second.get_entries())
                (void) sec.get_entry(s.first + "." + e.first, "");
        }
    }
    catch (std::exception const&)
    {
        // hpx::exception is how the parser reports bad syntax
    }
    return 0;
}
