// libFuzzer harness: hpx::program_options (HPX's command-line / config-file
// parser). The first byte selects the entry point:
//   even: parse_config_file on the rest as an INI-style config file
//   odd : split_unix on the rest, then command_line_parser over the words
#include <hpx/modules/program_options.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <sstream>
#include <string>
#include <vector>

namespace po = hpx::program_options;

static po::options_description make_desc()
{
    po::options_description desc("fuzz");
    // clang-format off
    desc.add_options()
        ("help,h", "help")
        ("verbose,v", po::bool_switch(), "verbose")
        ("level,l", po::value<int>()->default_value(1), "level")
        ("name,n", po::value<std::string>(), "name")
        ("ratio", po::value<double>(), "ratio")
        ("input,I", po::value<std::vector<std::string>>()->composing(), "inputs")
        ("section.key", po::value<std::string>(), "dotted")
        ("flag", po::value<bool>()->implicit_value(true), "flag");
    // clang-format on
    return desc;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    if (size < 1)
        return 0;
    std::string text(reinterpret_cast<char const*>(data + 1), size - 1);
    po::options_description desc = make_desc();
    po::positional_options_description pos;
    pos.add("input", -1);
    try
    {
        po::variables_map vm;
        if ((data[0] & 1) == 0)
        {
            std::istringstream is(text);
            po::store(po::parse_config_file(is, desc, true), vm);
        }
        else
        {
            std::vector<std::string> args = po::split_unix(text);
            po::store(po::command_line_parser(args)
                          .options(desc)
                          .positional(pos)
                          .allow_unregistered()
                          .run(),
                vm);
        }
        po::notify(vm);
    }
    catch (std::exception const&)
    {
        // po::error (and its subclasses) are how bad input is rejected
    }
    return 0;
}
