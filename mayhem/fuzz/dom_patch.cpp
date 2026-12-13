// Fuzzes AzCore's generic DOM (used by prefabs and the DocumentPropertyEditor): the input is
// "<document JSON>\0<patch JSON>". Both are read through the JSON DOM backend, the second is turned
// into a Dom::Patch (JSON Patch operations with Dom::Path parsing) and applied to the first, then
// the result is diffed against the original (GenerateHierarchicalDeltaPatch) and written back to JSON.
#include "assert_crash.h"
#include <AzCore/DOM/Backends/JSON/JsonBackend.h>
#include <AzCore/DOM/DomComparison.h>
#include <AzCore/DOM/DomPatch.h>
#include <AzCore/DOM/DomPath.h>
#include <AzCore/DOM/DomUtils.h>
#include <AzCore/Name/NameDictionary.h>
#include <AzCore/std/string/string.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    // DOM keys are AZ::Names, which need the global NameDictionary (as the engine creates at startup).
    // Like the engine, destroy it again before static destructors run: the atexit handler runs before
    // the destructors of the AzCore statics constructed earlier, so no static AZ::Name is released into
    // a dictionary whose allocator environment is already gone.
    MayhemFuzz::CrashOnAssert();
    AZ::NameDictionary::Create();
    atexit([] { AZ::NameDictionary::Destroy(); });
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const char* text = reinterpret_cast<const char*>(data);
    const void* nul = memchr(data, 0, size);
    const size_t docLen = nul ? static_cast<size_t>(static_cast<const uint8_t*>(nul) - data) : size;
    // Owned, NUL-terminated copies: AZ::Dom::Json::VisitSerializedJson peeks at buffer[size] to pick its
    // fast path, so (like every engine caller, which passes AZStd::string contents) it needs a terminator.
    const AZStd::string docText(text, docLen);
    const AZStd::string patchText = nul ? AZStd::string(text + docLen + 1, size - docLen - 1) : AZStd::string();

    AZ::Dom::JsonBackend<> backend;
    auto doc = AZ::Dom::Utils::SerializedStringToValue(backend, docText, AZ::Dom::Lifetime::Temporary);
    if (!doc.IsSuccess())
    {
        return 0;
    }
    AZStd::string out;
    if (patchText.empty())
    {
        // Document only: also treat it as a path string and round-trip it.
        AZ::Dom::Path path(docText);
        out = path.ToString();
        AZ::Dom::Utils::ValueToSerializedString(backend, doc.GetValue(), out);
        return 0;
    }
    auto patchValue = AZ::Dom::Utils::SerializedStringToValue(backend, patchText, AZ::Dom::Lifetime::Temporary);
    if (!patchValue.IsSuccess())
    {
        return 0;
    }
    auto patch = AZ::Dom::Patch::CreateFromDomRepresentation(patchValue.TakeValue());
    if (!patch.IsSuccess())
    {
        return 0;
    }
    auto result = patch.GetValue().Apply(doc.GetValue());
    if (result.IsSuccess())
    {
        auto delta = AZ::Dom::GenerateHierarchicalDeltaPatch(doc.GetValue(), result.GetValue());
        auto back = delta.m_inversePatches.Apply(result.GetValue());
        AZ::Dom::Utils::ValueToSerializedString(backend, result.GetValue(), out);
        (void)back;
    }
    return 0;
}
