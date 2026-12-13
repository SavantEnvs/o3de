// Fuzzes AzCore's compressed streams (AZ::IO::CompressorStream, AzCore/IO/Compressor*): the input is a
// compressed-stream file (CompressorHeader, then the ZLib or ZStd compressor's own header and seek-point
// table, then compressed blocks) read through a MemoryStream, the way compressed asset files are opened.
// The whole uncompressed payload is read in odd-sized chunks, then a few chunks at seek offsets.
// No state is kept across inputs.
#include "assert_crash.h"
#include <AzCore/IO/CompressorStream.h>
#include <AzCore/IO/GenericStreams.h>
#include <stdint.h>
#include <stddef.h>

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    AZ::IO::MemoryStream memory(data, size);
    AZ::IO::CompressorStream stream(&memory, false);
    if (!stream.IsCompressed())
    {
        return 0;
    }
    // The uncompressed size comes from the input's header; cap how much is read so a huge claimed size
    // costs time, not the whole run.
    const AZ::u64 total = stream.GetUncompressedLength();
    const AZ::u64 limit = total < (8u << 20) ? total : (8u << 20);
    static uint8_t buffer[4099];
    AZ::u64 offset = 0;
    while (offset < limit)
    {
        const AZ::u64 want = (limit - offset) < sizeof(buffer) ? (limit - offset) : sizeof(buffer);
        const AZ::IO::SizeType got = stream.ReadAtOffset(want, buffer, offset);
        if (got == 0)
        {
            break;
        }
        offset += got;
    }
    if (limit > 0)
    {
        const AZ::u64 offsets[] = { limit / 2, limit - 1, limit / 3, 0 };
        for (AZ::u64 at : offsets)
        {
            stream.ReadAtOffset(97, buffer, at);
        }
    }
    return 0;
}
