// Known-answer checks for the code the harnesses fuzz (used by mayhem/test.sh). Each line printed is
// "<check> <value>"; test.sh compares the output against fixed expected values.
#include "fuzz_common.h"
#include "lua_fixture.h"
#include <AzCore/IO/GenericStreams.h>
#include <AzCore/IO/ByteContainerStream.h>
#include <AzCore/Serialization/Json/JsonSerialization.h>
#include <AzCore/Serialization/Json/JsonUtils.h>
#include <AzCore/Serialization/ObjectStream.h>
#include <AzCore/Serialization/Utils.h>
#include <AzCore/Settings/SettingsRegistryImpl.h>
#include <AzCore/IO/CompressorStream.h>
#include <AzCore/IO/CompressorZLib.h>
#include <AzCore/IO/CompressorZStd.h>
#include <AzCore/Settings/CommandLine.h>
#include <AzCore/Settings/ConfigParser.h>
#include <AzCore/std/string/regex.h>
#include <stdio.h>
#include <string.h>

namespace
{
    // Writes `text` through a CompressorStream with the given compressor (the format the
    // compressor_stream target reads) and returns the compressed bytes.
    AZStd::vector<AZ::u8> Compress(AZ::u32 compressorId, const char* text)
    {
        AZStd::vector<AZ::u8> bytes;
        AZ::IO::ByteContainerStream<AZStd::vector<AZ::u8>> raw(&bytes);
        {
            AZ::IO::CompressorStream stream(&raw, false);
            stream.WriteCompressedHeader(compressorId);
            stream.Write(strlen(text), text);
        }
        return bytes;
    }

    // Reads a compressed stream back; returns the uncompressed text ("-" if not compressed).
    AZStd::string Decompress(const AZStd::vector<AZ::u8>& bytes)
    {
        AZ::IO::MemoryStream memory(bytes.data(), bytes.size());
        AZ::IO::CompressorStream stream(&memory, false);
        if (!stream.IsCompressed())
        {
            return "-";
        }
        AZStd::string out(static_cast<size_t>(stream.GetUncompressedLength()), '\0');
        out.resize(stream.ReadAtOffset(out.size(), out.data(), 0));
        return out;
    }
}

int main(int argc, char** argv)
{
    auto& ctx = MayhemFuzz::GetContexts();

    // 1. JSON serialization
    const char* json = R"({"int":42,"float":2.5,"bool":true,"string":"hello","list":[3,1,4,1,5],
        "position":[1.0,2.0,3.0],"table":{"pi":3.25},"inner":{"name":"in","value":7,"weights":[0.5,0.25]},
        "inners":[{"Key":9,"Value":{"name":"nine","value":99}}]})";
    auto parsed = AZ::JsonSerializationUtils::ReadJsonString(json);
    printf("json_parse %d\n", parsed.IsSuccess() ? 1 : 0);
    if (parsed.IsSuccess())
    {
        AZ::JsonDeserializerSettings settings;
        settings.m_serializeContext = &ctx.m_serialize;
        settings.m_registrationContext = &ctx.m_json;
        MayhemFuzz::Root root;
        auto result = AZ::JsonSerialization::Load(root, parsed.GetValue(), settings);
        printf("json_load_ok %d\n", result.GetProcessing() == AZ::JsonSerializationResult::Processing::Completed ? 1 : 0);
        int listSum = 0;
        for (int v : root.m_list) listSum += v;
        printf("json_int %d\njson_float %.2f\njson_bool %d\njson_string %s\njson_list %zu %d\n",
            root.m_int, root.m_float, root.m_bool ? 1 : 0, root.m_string.c_str(), root.m_list.size(), listSum);
        printf("json_position %.1f %.1f %.1f\n", float(root.m_position.GetX()), float(root.m_position.GetY()), float(root.m_position.GetZ()));
        printf("json_table %.2f\n", root.m_table.count("pi") ? root.m_table["pi"] : -1.0);
        printf("json_inner %s %llu %zu\n", root.m_inner.m_name.c_str(), (unsigned long long)root.m_inner.m_value, root.m_inner.m_weights.size());
        printf("json_inners %zu %s\n", root.m_inners.size(), root.m_inners.count(9) ? root.m_inners[9].m_name.c_str() : "-");

        // 2. ObjectStream round trip (XML) of the loaded object
        AZStd::vector<char> buffer;
        AZ::IO::ByteContainerStream<AZStd::vector<char>> out(&buffer);
        bool saved = AZ::Utils::SaveObjectToStream(out, AZ::DataStream::ST_XML, &root, &ctx.m_serialize);
        MayhemFuzz::Root* copy = AZ::Utils::LoadObjectFromBuffer<MayhemFuzz::Root>(buffer.data(), buffer.size(), &ctx.m_serialize);
        printf("objstream_xml %d %d\n", saved ? 1 : 0, copy ? 1 : 0);
        if (copy)
        {
            printf("objstream_values %d %s %zu %s\n", copy->m_int, copy->m_string.c_str(), copy->m_list.size(), copy->m_inner.m_name.c_str());
            delete copy;
        }
    }

    // 3. Settings registry: merge patch then JSON patch
    AZ::SettingsRegistryImpl registry;
    registry.MergeSettings(R"({"O3DE":{"a":1,"b":{"c":"x"}}})", AZ::SettingsRegistryInterface::Format::JsonMergePatch);
    registry.MergeSettings(R"([{"op":"replace","path":"/O3DE/a","value":5},{"op":"add","path":"/O3DE/b/d","value":"y"},{"op":"remove","path":"/O3DE/b/c"}])",
        AZ::SettingsRegistryInterface::Format::JsonPatch);
    AZ::s64 a = 0;
    AZStd::string d, c = "absent";
    bool gotA = registry.Get(a, "/O3DE/a");
    bool gotD = registry.Get(d, "/O3DE/b/d");
    bool gotC = registry.Get(c, "/O3DE/b/c");
    printf("setreg %d %lld %d %s %d %s\n", gotA ? 1 : 0, (long long)a, gotD ? 1 : 0, d.c_str(), gotC ? 1 : 0, c.c_str());

    // 4. Compressor streams: ZLib round trip. (ZStd is read-only here: AzCore's ZStd::StartCompressor
    // passes a null allocator to zstd, so compressing with CompressorZStd crashes; reading works.)
    const char* plain = "the quick brown fox jumps over the lazy dog, the quick brown fox jumps again";
    auto zlib = Compress(AZ::IO::CompressorZLib::TypeId(), plain);
    printf("compress_zlib %d %zu\n", Decompress(zlib) == plain ? 1 : 0, Decompress(zlib).size());
    printf("compress_plain %s\n", Decompress(AZStd::vector<AZ::u8>(plain, plain + 10)).c_str());
    if (argc > 1)
    {
        // Seed generator for the compressor_stream target: oracle <dir> writes zlib.bin and prints the
        // two compressor ids.
        AZStd::string path = AZStd::string(argv[1]) + "/zlib.bin";
        if (FILE* f = fopen(path.c_str(), "wb"))
        {
            fwrite(zlib.data(), 1, zlib.size(), f);
            fclose(f);
        }
        fprintf(stderr, "ids zlib=%08x zstd=%08x\n", AZ::IO::CompressorZLib::TypeId(), AZ::IO::CompressorZStd::TypeId());
    }

    // 5. INI config parser
    const char ini[] = "; comment\nkey1 = value1\n# other\n[Section A]\nkey2=  value two  \nnovalue\n";
    AZStd::string iniOut;
    AZ::Settings::ConfigParserSettings iniSettings;
    iniSettings.m_parseConfigEntryFunc = [&iniOut](const AZ::Settings::ConfigParserSettings::ConfigEntry& e)
    {
        iniOut += AZStd::string::format("%.*s:%.*s=%.*s;", AZ_STRING_ARG(e.m_sectionHeader), AZ_STRING_ARG(e.m_keyValuePair.m_key),
            AZ_STRING_ARG(e.m_keyValuePair.m_value));
        return true;
    };
    AZ::IO::MemoryStream iniStream(ini, sizeof(ini) - 1);
    bool iniOk = static_cast<bool>(AZ::Settings::ParseConfigFile(iniStream, iniSettings));
    printf("config_ini %d %s\n", iniOk ? 1 : 0, iniOut.c_str());

    // 6. Command line parsing
    AZStd::string_view cmd[] = { "game", "-level", "town", "--fps=60", "-tags", "a,b", "extra" };
    AZ::CommandLine commandLine;
    commandLine.Parse(AZStd::span<const AZStd::string_view>(cmd));
    printf("cmdline %d %s %s %zu %zu %s\n", commandLine.HasSwitch("level") ? 1 : 0, commandLine.GetSwitchValue("level").c_str(),
        commandLine.GetSwitchValue("fps").c_str(), commandLine.GetNumSwitchValues("tags"), commandLine.GetNumMiscValues(),
        commandLine.GetMiscValue(1).c_str());

    // 7. AZStd::regex
    AZStd::regex re("([a-z]+)-(\\d+)");
    AZStd::smatch m;
    AZStd::string subject = "id: item-1234 end";
    bool found = AZStd::regex_search(subject, m, re);
    printf("regex %d %d %s %s %d\n", re.Valid() ? 1 : 0, found ? 1 : 0, found ? AZStd::string(m[1].str()).c_str() : "-",
        found ? AZStd::string(m[2].str()).c_str() : "-", AZStd::regex_match(AZStd::string("abc"), AZStd::regex("a.c")) ? 1 : 0);
    AZStd::regex bad("(unclosed");
    printf("regex_bad %d\n", bad.Valid() ? 1 : 0);

    // 8. Lua ScriptContext as the lua_script target prepares it: BehaviorContext calls work, and the
    // removed standard-library entry points (files, commands, bytecode loading) fail.
    {
        AZ::ScriptContext lua;
        lua.SetErrorHook([](AZ::ScriptContext*, AZ::ScriptContext::ErrorType, const char*) {});
        MayhemFuzz::PrepareScriptContext(lua);
        lua_State* L = lua.NativeContext();
        bool mathOk = lua.Execute("len = Vector3(1, 2, 2):GetLength() joined = FuzzCalls.Join('a', 'b', 'c', 'd')");
        lua_getglobal(L, "len");
        double len = lua_tonumber(L, -1);
        lua_getglobal(L, "joined");
        const char* joined = lua_tostring(L, -1);
        printf("lua_math %d %.1f %s\n", mathOk ? 1 : 0, len, joined ? joined : "-");
        lua_pop(L, 2);
        bool ioOpen = lua.Execute("assert(io.open('/tmp/o3de_lua_sandbox_probe', 'w'))");
        bool osExecute = lua.Execute("os.execute('true')");
        bool osExit = lua.Execute("os.exit(3)");
        bool bytecode = lua.Execute("assert(load(string.dump(function() return 1 end)))");
        bool source = lua.Execute("assert(load('return 2')() == 2) assert(os.clock() >= 0 and os.time() > 0)");
        printf("lua_sandbox %d %d %d %d %d\n", ioOpen ? 1 : 0, osExecute ? 1 : 0, osExit ? 1 : 0, bytecode ? 1 : 0, source ? 1 : 0);
    }
    return 0;
}
