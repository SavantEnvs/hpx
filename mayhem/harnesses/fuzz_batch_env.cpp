// libFuzzer harness: hpx::util::batch_environment, which HPX builds at startup
// from the batch scheduler's environment. The input supplies the SLURM job
// variables (SLURM_STEP_NODELIST is parsed by a Boost.Spirit hostlist grammar
// with [a-b,c] range expansion; SLURM_STEP_TASKS_PER_NODE and
// SLURM_JOB_CPUS_PER_NODE use the "N(xM),..." count grammar) or a PBS node
// file. Fields are separated by NUL bytes:
//   byte 0 bit 0: 0 = SLURM, 1 = PBS
//   SLURM: NODELIST \0 TASKS_PER_NODE \0 JOB_CPUS_PER_NODE \0 NODEID \0
//          PROCID \0 STEP_NUM_TASKS
//   PBS:   node file contents \0 PBS_NODENUM \0 PBS_NUM_PPN
#include <hpx/batch_environments/batch_environment.hpp>
#include <hpx/modules/errors.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

    char const* const all_vars[] = {"SLURM_STEP_NODELIST",
        "SLURM_STEP_TASKS_PER_NODE", "SLURM_JOB_CPUS_PER_NODE", "SLURM_NODEID",
        "SLURM_PROCID", "SLURM_STEP_NUM_TASKS", "SLURM_CPUS_PER_TASK",
        "PBS_NODENUM", "PBS_NUM_PPN", "PBS_NODEFILE", "ALPS_APP_PE",
        "PJM_NODE", "FLUX_JOB_NNODES", "PMIX_RANK", "PBS_NP"};

    void clear_env()
    {
        for (char const* v : all_vars)
            unsetenv(v);
    }

    // The hostlist grammar expands "p[a-b,c]" into one name per element and
    // several bracketed groups in one name multiply. Bound only the size of
    // that expansion (at most 4096 names, computed from the ranges the input
    // spells out) so the fuzzer explores the parser rather than allocating
    // hundreds of millions of strings; hostnames like "node1234" or
    // "c[0001-0004]" still reach the grammar.
    bool bounded_nodelist(std::string const& s)
    {
        constexpr unsigned long long max_names = 4096;
        unsigned long long total = 1;
        std::size_t i = 0;
        while ((i = s.find('[', i)) != std::string::npos)
        {
            std::size_t const close = s.find(']', i);
            if (close == std::string::npos)
                break;    // unterminated: let the grammar reject it
            unsigned long long group = 0;
            unsigned long long lo = 0, cur = 0;
            bool in_range = false, have_digit = false;
            for (std::size_t j = i + 1; j <= close; ++j)
            {
                char const c = s[j];
                if (c >= '0' && c <= '9')
                {
                    if (cur > (~0ULL - 9) / 10)
                        return false;
                    cur = cur * 10 + static_cast<unsigned>(c - '0');
                    have_digit = true;
                }
                else if (c == '-' && !in_range)
                {
                    lo = cur;
                    cur = 0;
                    in_range = true;
                    have_digit = false;
                }
                else    // ',' or ']' or anything the grammar will judge
                {
                    if (in_range && have_digit)
                        group += (cur >= lo ? cur - lo : lo - cur) + 1;
                    else
                        group += 1;
                    if (group > max_names)
                        return false;
                    lo = cur = 0;
                    in_range = have_digit = false;
                }
            }
            total *= group == 0 ? 1 : group;
            if (total > max_names)
                return false;
            i = close + 1;
        }
        return true;
    }

    // Scratch file for the PBS node file: under $TMPDIR (fallback /tmp),
    // unique per process via mkstemp.
    std::string write_nodefile(std::string const& content)
    {
        char const* tmp = std::getenv("TMPDIR");
        std::string path = std::string(tmp && *tmp ? tmp : "/tmp") +
            "/hpx_fuzz_pbs_nodefile.XXXXXX";
        int const fd = mkstemp(&path[0]);
        if (fd < 0)
            return {};
        std::size_t off = 0;
        while (off < content.size())
        {
            ssize_t const n =
                write(fd, content.data() + off, content.size() - off);
            if (n <= 0)
                break;
            off += static_cast<std::size_t>(n);
        }
        close(fd);
        return path;
    }

    void set_or_default(char const* name, std::string const& v,
        char const* def)
    {
        setenv(name, v.empty() ? def : v.c_str(), 1);
    }
}    // namespace

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size)
{
    if (size < 1 || size > 4096)
        return 0;
    bool const pbs = data[0] & 1;
    std::vector<std::string> f;
    f.emplace_back();
    for (size_t i = 1; i < size; ++i)
    {
        if (data[i] == 0)
            f.emplace_back();
        else
            f.back() += static_cast<char>(data[i]);
    }
    f.resize(6);

    clear_env();
    std::string nodefile;
    if (!pbs)
    {
        if (!bounded_nodelist(f[0]))
            return 0;
        setenv("SLURM_STEP_NODELIST", f[0].c_str(), 1);
        set_or_default("SLURM_STEP_TASKS_PER_NODE", f[1], "1");
        set_or_default("SLURM_JOB_CPUS_PER_NODE", f[2], "1");
        set_or_default("SLURM_NODEID", f[3], "0");
        set_or_default("SLURM_PROCID", f[4], "0");
        if (!f[5].empty())
            setenv("SLURM_STEP_NUM_TASKS", f[5].c_str(), 1);
    }
    else
    {
        nodefile = write_nodefile(f[0]);
        if (nodefile.empty())
            return 0;
        setenv("PBS_NODEFILE", nodefile.c_str(), 1);
        set_or_default("PBS_NODENUM", f[1], "0");
        if (!f[2].empty())
            setenv("PBS_NUM_PPN", f[2].c_str(), 1);
    }

    try
    {
        std::vector<std::string> nodelist;
        hpx::util::batch_environment env(nodelist, false, false, true);
        (void) env.found_batch_environment();
        (void) env.get_batch_name();
        (void) env.retrieve_number_of_threads();
        (void) env.retrieve_number_of_localities();
        (void) env.retrieve_node_number();
        if (!nodelist.empty())
            (void) env.init_from_nodelist(nodelist, nodelist.front(), false);
        (void) env.agas_host_name("localhost");
        (void) env.agas_node();
    }
    catch (std::exception const&)
    {
        // hpx::exception / bad_lexical_cast report malformed numbers
    }

    clear_env();
    if (!nodefile.empty())
        std::remove(nodefile.c_str());
    return 0;
}
