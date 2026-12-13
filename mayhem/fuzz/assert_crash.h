#pragma once
// Makes every AZ_Assert (and RAPIDJSON_ASSERT, which AzCore maps onto it) halt the process, as the
// engine does with `sys_asserts 3`. Without a Debug::Trace object, ITrace::Instance() is a default
// tracer that only prints asserts; and Trace's own default verbosity only logs them and carries on
// (Debug/Trace.cpp: assertLevel_log). Either way a broken AzCore invariant would never stop the fuzzer.
// So, as the engine does at start-up, create the Trace, Init() it (which creates the verbosity setting
// in the AZ::Environment) and raise the verbosity to assertLevel_crash, where Trace::Assert ends in
// AZ_Crash(), a deliberate null write that ASan reports with the assert's stack. Like the engine,
// Destroy() it again from an atexit handler, before AzCore's static destructors release the
// Environment variables.
#include <AzCore/Debug/Trace.h>
#include <stdlib.h>

namespace MayhemFuzz
{
    inline void CrashOnAssert()
    {
        static AZ::Debug::Trace* tracer = new AZ::Debug::Trace();
        tracer->Init();
        AZ::Debug::Trace::SetAssertVerbosityLevel(3); // assertLevel_crash
        atexit([] { tracer->Destroy(); });
    }
}
