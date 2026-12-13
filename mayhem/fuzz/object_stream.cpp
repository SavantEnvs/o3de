// Fuzzes AzCore's ObjectStream reader (the XML / JSON / binary container format behind slices,
// catalogs and most engine assets) via AZ::Utils::LoadObjectFromStream with no target type, so any
// reflected class the stream names (math types, containers, the test structs) can be instantiated.
#include "assert_crash.h"
#include "fuzz_common.h"
#include <AzCore/Asset/AssetCommon.h>
#include <AzCore/IO/GenericStreams.h>
#include <AzCore/Serialization/ObjectStream.h>
#include <AzCore/Serialization/Utils.h>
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
    AZ::IO::MemoryStream stream(data, size);
    // No asset manager exists in the harness: never try to load referenced assets.
    AZ::ObjectStream::FilterDescriptor filter(&AZ::Data::AssetFilterNoAssetLoading);
    AZ::Uuid loadedType = AZ::Uuid::CreateNull();
    auto readyCB = [&](void* classPtr, const AZ::Uuid& classId, AZ::SerializeContext* sc)
    {
        loadedType = classId;
        if (const AZ::SerializeContext::ClassData* classData = sc->FindClassData(classId))
        {
            if (classData->m_factory)
            {
                classData->m_factory->Destroy(classPtr);
            }
        }
    };
    AZ::ObjectStream::LoadBlocking(&stream, ctx.m_serialize,
        AZ::ObjectStream::ClassReadyCB(readyCB), filter);
    return 0;
}
