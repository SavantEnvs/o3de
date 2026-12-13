// Fuzzes the AzCore Settings Registry: MergeSettings with RFC 6902 JSON Patch or RFC 7386 JSON Merge
// Patch documents (the .setreg / .setregpatch formats) applied to a pre-seeded registry, then walks
// the whole registry with a visitor. A fresh registry is built per input.
#include "assert_crash.h"
#include <AzCore/Settings/SettingsRegistryImpl.h>
#include <stdint.h>
#include <stddef.h>

namespace
{
    struct Walker : AZ::SettingsRegistryInterface::Visitor
    {
        using AZ::SettingsRegistryInterface::Visitor::Visit;
        size_t m_count = 0;
        AZ::SettingsRegistryInterface::VisitResponse Traverse(const AZ::SettingsRegistryInterface::VisitArgs&,
            AZ::SettingsRegistryInterface::VisitAction) override
        {
            ++m_count;
            return AZ::SettingsRegistryInterface::VisitResponse::Continue;
        }
        void Visit(const AZ::SettingsRegistryInterface::VisitArgs&, AZStd::string_view value) override { m_count += value.size(); }
    };
}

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
    using Format = AZ::SettingsRegistryInterface::Format;
    const Format format = (data[0] & 1) ? Format::JsonPatch : Format::JsonMergePatch;
    const AZStd::string_view anchor = (data[0] & 2) ? AZStd::string_view("/O3DE/Fuzz") : AZStd::string_view("");
    AZ::SettingsRegistryImpl registry;
    registry.MergeSettings(R"({"O3DE":{"Fuzz":{"list":[1,2,3],"name":"seed","nested":{"x":1.5,"flag":true}}}})",
        Format::JsonMergePatch);
    registry.MergeSettings(AZStd::string_view(reinterpret_cast<const char*>(data + 1), size - 1), format, anchor);
    Walker walker;
    registry.Visit(walker, "");
    AZ::s64 i = 0;
    registry.Get(i, "/O3DE/Fuzz/list/0");
    AZStd::string s;
    registry.Get(s, "/O3DE/Fuzz/name");
    return 0;
}
