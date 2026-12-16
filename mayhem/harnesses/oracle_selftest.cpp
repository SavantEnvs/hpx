// Known-answer oracle for mayhem/test.sh: drives the same HPX parsers the
// fuzz targets reach (serialization archive, INI section, program_options,
// sed/glob patterns) on fixed inputs and prints the results; test.sh diffs
// the output against golden values.
#include <hpx/modules/errors.hpp>
#include <hpx/modules/ini.hpp>
#include <hpx/modules/program_options.hpp>
#include <hpx/serialization/input_archive.hpp>
#include <hpx/serialization/map.hpp>
#include <hpx/serialization/output_archive.hpp>
#include <hpx/serialization/serialize.hpp>
#include <hpx/serialization/string.hpp>
#include <hpx/serialization/vector.hpp>
#include <hpx/util/regex_from_pattern.hpp>
#include <hpx/util/sed_transform.hpp>

#include <cstdio>
#include <exception>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace po = hpx::program_options;

int main()
{
    // serialization round trip
    {
        std::map<std::string, std::vector<int>> in{{"a", {1, 2, 3}}, {"bc", {}},
            {"xyz", {-7, 42}}};
        std::vector<char> buf;
        {
            hpx::serialization::output_archive oa(buf);
            oa << in;
        }
        std::map<std::string, std::vector<int>> out;
        hpx::serialization::input_archive ia(buf, buf.size());
        ia >> out;
        std::cout << "serialization:";
        for (auto const& [k, v] : out)
        {
            std::cout << " " << k << "=";
            for (int x : v)
                std::cout << x << ",";
        }
        std::cout << "\n";

        // truncated archive must be rejected
        std::vector<char> cut(buf.begin(), buf.begin() + buf.size() / 2);
        try
        {
            hpx::serialization::input_archive ib(cut, cut.size());
            std::map<std::string, std::vector<int>> bad;
            ib >> bad;
            std::cout << "truncated: accepted\n";
        }
        catch (std::exception const&)
        {
            std::cout << "truncated: rejected\n";
        }
    }

    // INI parsing with expansion
    {
        hpx::util::section sec;
        std::vector<std::string> lines{"[app]", "base = /opt/x",
            "path = $[app.base]/lib", "# comment", "n = 17",
            "[app.sub]", "k = ${HPX_ORACLE_UNSET_VAR:fb}", "m = $[app.n]"};
        sec.parse("<oracle>", lines, false);
        std::cout << "ini: path=" << sec.get_entry("app.path", "?")
                  << " n=" << sec.get_entry("app.n", "?")
                  << " k=" << sec.get_entry("app.sub.k", "?")
                  << " m=" << sec.get_entry("app.sub.m", "?")
                  << " missing=" << sec.get_entry("app.none", "dflt") << "\n";
    }

    // program_options
    {
        po::options_description desc("o");
        desc.add_options()("level,l", po::value<int>()->default_value(1), "")(
            "name", po::value<std::string>(), "")(
            "input,I", po::value<std::vector<std::string>>(), "");
        std::vector<std::string> args =
            po::split_unix("--level=5 --name 'hello world' -I a -I \"b c\"");
        po::variables_map vm;
        po::store(po::command_line_parser(args).options(desc).run(), vm);
        po::notify(vm);
        std::cout << "po: words=" << args.size()
                  << " level=" << vm["level"].as<int>()
                  << " name=" << vm["name"].as<std::string>() << " inputs=";
        for (auto const& s : vm["input"].as<std::vector<std::string>>())
            std::cout << "[" << s << "]";
        std::cout << "\n";
        try
        {
            po::variables_map vm2;
            std::vector<std::string> bad{"--level=notanumber"};
            po::store(po::command_line_parser(bad).options(desc).run(), vm2);
            std::cout << "po-bad: accepted\n";
        }
        catch (po::error const&)
        {
            std::cout << "po-bad: rejected\n";
        }
    }

    // sed + glob patterns
    {
        std::string s, r;
        bool ok = hpx::util::parse_sed_expression("s/foo/bar/", s, r);
        hpx::util::sed_transform t("s/a+/X/");
        std::cout << "sed: ok=" << ok << " search=" << s << " replace=" << r
                  << " applied=" << t("baaad") << "\n";
        std::cout << "glob: " << hpx::util::regex_from_pattern("a*b?.c")
                  << "\n";
    }
    return 0;
}
