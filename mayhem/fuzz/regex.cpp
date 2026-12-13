// Fuzzes AZStd's own regular-expression engine (AzCore/std/string/regex_impl.h, used for wildcard,
// file-tag and asset pattern matching): byte 0 picks the grammar (ECMAScript, basic, extended, awk, grep,
// egrep) and icase/nosubs; the rest is split in half, the first half compiled as a pattern and the second
// searched with regex_search (with sub-matches) and matched with regex_match. AZStd::regex reports a bad
// pattern through Valid()/GetError() instead of throwing. No state is kept across inputs.
#include "assert_crash.h"
#include <AzCore/std/string/regex.h>
#include <AzCore/std/string/string.h>
#include <stdint.h>
#include <stddef.h>

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1)
    {
        return -1;
    }
    using namespace AZStd::regex_constants;
    static const syntax_option_type grammars[] = { ECMAScript, basic, extended, awk, grep, egrep };
    syntax_option_type flags = grammars[(data[0] & 0x7) % 6];
    if (data[0] & 0x10)
    {
        flags = flags | icase;
    }
    if (data[0] & 0x20)
    {
        flags = flags | nosubs;
    }
    const char* rest = reinterpret_cast<const char*>(data + 1);
    const size_t restLen = size - 1;
    const size_t patternLen = restLen / 2;
    const AZStd::string pattern(rest, patternLen);
    const AZStd::string subject(rest + patternLen, restLen - patternLen);

    AZStd::regex re(pattern.c_str(), pattern.size(), flags);
    if (!re.Valid())
    {
        return 0;
    }
    AZStd::smatch matches;
    if (AZStd::regex_search(subject, matches, re))
    {
        size_t total = 0;
        for (size_t i = 0; i < matches.size(); ++i)
        {
            total += matches[i].length();
        }
        (void)total;
    }
    AZStd::regex_match(subject.begin(), subject.end(), re);
    return 0;
}
