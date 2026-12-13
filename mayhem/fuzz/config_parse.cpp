// Fuzzes AzCore's INI-style config parser (AZ::Settings::ParseConfigFile, AzCore/Settings/ConfigParser:
// comment and section-header filters, key/value splitting, the 4096-byte line limit) over a MemoryStream
// of the input, then the same input as a command line (AZ::CommandLine::Parse, AzCore/Settings/
// CommandLineParser: option prefixes, "--key=value" splitting, comma-separated values) split on
// whitespace, round-tripped through Dump and Parse again. These read .cfg/.ini files and launch
// arguments. No state is kept across inputs.
#include "assert_crash.h"
#include <AzCore/IO/GenericStreams.h>
#include <AzCore/Settings/CommandLine.h>
#include <AzCore/Settings/ConfigParser.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>
#include <AzCore/std/string/string_view.h>
#include <stdint.h>
#include <stddef.h>

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    size_t entries = 0;
    size_t bytes = 0;
    AZ::Settings::ConfigParserSettings settings;
    settings.m_parseConfigEntryFunc = [&entries, &bytes](const AZ::Settings::ConfigParserSettings::ConfigEntry& entry)
    {
        ++entries;
        bytes += entry.m_keyValuePair.m_key.size() + entry.m_keyValuePair.m_value.size() + entry.m_sectionHeader.size();
        return true;
    };
    AZ::IO::MemoryStream stream(data, size);
    auto outcome = AZ::Settings::ParseConfigFile(stream, settings);
    (void)outcome;

    const AZStd::string text(reinterpret_cast<const char*>(data), size);
    AZStd::vector<AZStd::string_view> args;
    AZStd::string_view tokens(text);
    while (!tokens.empty())
    {
        const size_t start = tokens.find_first_not_of(" \t\r\n");
        if (start == AZStd::string_view::npos)
        {
            break;
        }
        tokens = tokens.substr(start);
        const size_t end = tokens.find_first_of(" \t\r\n");
        args.push_back(tokens.substr(0, end));
        tokens = end == AZStd::string_view::npos ? AZStd::string_view() : tokens.substr(end);
    }
    AZ::CommandLine commandLine;
    commandLine.Parse(AZStd::span<const AZStd::string_view>(args.data(), args.size()));
    AZ::CommandLine::ParamContainer dumped;
    commandLine.Dump(dumped);
    AZ::CommandLine reparsed;
    reparsed.Parse(dumped);
    for (const auto& arg : reparsed)
    {
        bytes += arg.m_option.size() + arg.m_value.size();
        if (!arg.m_option.empty())
        {
            bytes += reparsed.GetNumSwitchValues(arg.m_option);
        }
    }
    (void)entries;
    (void)bytes;
    return 0;
}
