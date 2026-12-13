// Fuzzes AzCore's JSON serialization: RapidJSON parse (JsonSerializationUtils::ReadJsonString) and
// JsonSerialization::Load into a reflected struct with containers, math types, Uuid, smart pointers.
// The result is then stored back to JSON (JsonSerialization::Store) to exercise the writer.
#include "assert_crash.h"
#include "fuzz_common.h"
#include <AzCore/Serialization/Json/JsonSerialization.h>
#include <AzCore/Serialization/Json/JsonUtils.h>
#include <stdint.h>
#include <stddef.h>

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    auto& ctx = MayhemFuzz::GetContexts();
    auto parsed = AZ::JsonSerializationUtils::ReadJsonString(
        AZStd::string_view(reinterpret_cast<const char*>(data), size));
    if (!parsed.IsSuccess())
    {
        return 0;
    }
    AZ::JsonDeserializerSettings settings;
    settings.m_serializeContext = &ctx.m_serialize;
    settings.m_registrationContext = &ctx.m_json;
    settings.m_reporting = [](AZStd::string_view, AZ::JsonSerializationResult::ResultCode result, AZStd::string_view)
    {
        return result;
    };
    MayhemFuzz::Root root;
    AZ::JsonSerialization::Load(root, parsed.GetValue(), settings);

    rapidjson::Document out;
    AZ::JsonSerializerSettings storeSettings;
    storeSettings.m_serializeContext = &ctx.m_serialize;
    storeSettings.m_registrationContext = &ctx.m_json;
    storeSettings.m_keepDefaults = true;
    AZ::JsonSerialization::Store(out, out.GetAllocator(), root, storeSettings);
    return 0;
}
