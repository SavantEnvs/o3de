// Fuzzes AzCore's console (AZ::Console, AzCore/Console): each input line is a console command run with
// PerformCommand (the tokenizer, command lookup and the ConsoleTypeHelpers string-to-value conversion
// for every cvar type), then the whole input is split on whitespace, parsed with AZ::CommandLine and
// executed with ExecuteCommandLine, as the engine does with its launch command line and .cfg lines.
//
// State kept across inputs, on purpose: one Console holding only the cvars and functor below (every
// other functor AzCore registers is unregistered at start-up, so input cannot reach commands that act
// outside this process's console state). Every cvar is reset to its default and the deferred-command
// queue is cleared before each input, so the result depends only on the input.
#include "assert_crash.h"
#include <AzCore/Console/Console.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/Math/Color.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Vector2.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/Math/Vector4.h>
#include <AzCore/Preprocessor/Enum.h>
#include <AzCore/Settings/CommandLine.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/string/string.h>
#include <AzCore/std/string/string_view.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

namespace MayhemConsole
{
    AZ_ENUM_CLASS(FuzzEnum, One, (Five, 5), Six);

    AZ_CVAR(bool, fz_bool, false, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(char, fz_char, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(int8_t, fz_i8, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(int32_t, fz_i32, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(int64_t, fz_i64, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(uint16_t, fz_u16, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(uint64_t, fz_u64, 0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(float, fz_float, 0.0f, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(double, fz_double, 0.0, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::CVarFixedString, fz_string, "default", nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::Vector2, fz_vec2, AZ::Vector2(0.0f), nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::Vector3, fz_vec3, AZ::Vector3(0.0f), nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::Vector4, fz_vec4, AZ::Vector4(0.0f), nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::Quaternion, fz_quat, AZ::Quaternion::CreateIdentity(), nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(AZ::Color, fz_color, AZ::Color(0.0f, 0.0f, 0.0f, 0.0f), nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(FuzzEnum, fz_enum, FuzzEnum::One, nullptr, AZ::ConsoleFunctorFlags::Null, "");
    AZ_CVAR(int32_t, fz_readonly, 7, nullptr, AZ::ConsoleFunctorFlags::ReadOnly, "");

    static size_t s_funcArgs = 0;
    void fz_func(const AZ::ConsoleCommandContainer& args)
    {
        s_funcArgs += args.size();
        for (const auto& a : args)
        {
            s_funcArgs += a.size();
        }
    }
    AZ_CONSOLEFREEFUNC(fz_func, AZ::ConsoleFunctorFlags::Null, "");

    void Reset()
    {
        fz_bool = false; fz_char = 0; fz_i8 = 0; fz_i32 = 0; fz_i64 = 0; fz_u16 = 0; fz_u64 = 0;
        fz_float = 0.0f; fz_double = 0.0; fz_string = AZ::CVarFixedString("default");
        fz_vec2 = AZ::Vector2(0.0f); fz_vec3 = AZ::Vector3(0.0f); fz_vec4 = AZ::Vector4(0.0f);
        fz_quat = AZ::Quaternion::CreateIdentity(); fz_color = AZ::Color(0.0f, 0.0f, 0.0f, 0.0f);
        fz_enum = FuzzEnum::One; fz_readonly = 7; s_funcArgs = 0;
    }

    AZ::Console* g_console = nullptr;
}

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    using namespace MayhemConsole;
    g_console = new AZ::Console();
    g_console->LinkDeferredFunctors(AZ::ConsoleFunctorBase::GetDeferredHead());
    AZ::Interface<AZ::IConsole>::Register(g_console);
    // Allow-list: keep only this harness's functors.
    AZStd::vector<AZ::ConsoleFunctorBase*> others;
    g_console->VisitRegisteredFunctors([&others](AZ::ConsoleFunctorBase* functor)
    {
        AZStd::string_view name(functor->GetName());
        if (!name.starts_with("fz_"))
        {
            others.push_back(functor);
        }
    });
    for (AZ::ConsoleFunctorBase* functor : others)
    {
        g_console->UnregisterFunctor(functor);
    }
    // Shut the console down before static destructors run, as the engine does: deleting it moves the
    // cvars back to the deferred list, so their destructors (which run after this handler) do not call
    // into a console whose allocator environment is already gone.
    atexit([]
    {
        AZ::Interface<AZ::IConsole>::Unregister(g_console);
        delete g_console;
        g_console = nullptr;
    });
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    using namespace MayhemConsole;
    Reset();
    g_console->ClearDeferredConsoleCommands();

    const AZStd::string text(reinterpret_cast<const char*>(data), size);
    AZStd::string_view rest(text);
    while (!rest.empty())
    {
        const size_t eol = rest.find_first_of("\n\r");
        const AZStd::string line(rest.substr(0, eol));
        rest = eol == AZStd::string_view::npos ? AZStd::string_view() : rest.substr(eol + 1);
        g_console->PerformCommand(line.c_str(), AZ::ConsoleSilentMode::Silent);
    }

    // The same input as a launch command line: "-fz_i32 5 +fz_vec3 1,2,3 ..."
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
    g_console->ExecuteCommandLine(commandLine);
    g_console->ExecuteDeferredConsoleCommands();
    g_console->ClearDeferredConsoleCommands();
    return 0;
}
