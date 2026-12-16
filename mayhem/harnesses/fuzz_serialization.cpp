// libFuzzer harness: hpx::serialization::input_archive reading STL containers
// from untrusted bytes (the parcel / checkpoint wire format). The first byte
// selects the type to deserialize; the rest is the archive buffer.
#include <hpx/serialization/array.hpp>
#include <hpx/serialization/bitset.hpp>
#include <hpx/serialization/deque.hpp>
#include <hpx/serialization/input_archive.hpp>
#include <hpx/serialization/list.hpp>
#include <hpx/serialization/map.hpp>
#include <hpx/serialization/serialize.hpp>
#include <hpx/serialization/set.hpp>
#include <hpx/serialization/std_tuple.hpp>
#include <hpx/serialization/string.hpp>
#include <hpx/serialization/unordered_map.hpp>
#include <hpx/serialization/unordered_set.hpp>
#include <hpx/serialization/variant.hpp>
#include <hpx/serialization/vector.hpp>

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <list>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

template <typename T>
static void load(std::vector<char>& buf)
{
    hpx::serialization::input_archive ar(buf, buf.size());
    T value;
    ar >> value;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    if (size < 1)
        return 0;
    unsigned sel = data[0];
    std::vector<char> buf(data + 1, data + size);
    try
    {
        switch (sel % 14)
        {
        case 0: load<std::vector<int>>(buf); break;
        case 1: load<std::vector<std::string>>(buf); break;
        case 2: load<std::map<std::string, std::vector<int>>>(buf); break;
        case 3: load<std::set<std::string>>(buf); break;
        case 4: load<std::deque<double>>(buf); break;
        case 5: load<std::list<std::string>>(buf); break;
        case 6: load<std::unordered_map<int, std::string>>(buf); break;
        case 7: load<std::unordered_set<std::string>>(buf); break;
        case 8: load<std::variant<int, std::string, std::vector<char>>>(buf); break;
        case 9: load<std::tuple<int, std::string, double>>(buf); break;
        case 10: load<std::vector<std::vector<int>>>(buf); break;
        case 11: load<std::bitset<100>>(buf); break;
        case 12: load<std::array<std::string, 3>>(buf); break;
        default: load<std::string>(buf); break;
        }
    }
    catch (std::exception const&)
    {
        // hpx::exception (serialization_error) and std::bad_alloc etc. are
        // the documented way the archive rejects malformed input.
    }
    return 0;
}
