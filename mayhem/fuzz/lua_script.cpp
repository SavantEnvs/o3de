// Fuzzes AzCore's Lua scripting bridge: AZ::ScriptContext::Execute runs the input as a Lua source
// chunk in a ScriptContext bound to a BehaviorContext with AzCore's math types (Vector/Matrix/
// Transform/Quaternion... large by-value arguments and results) plus a class whose methods take
// many by-value math arguments, so calls go through the Lua<->BehaviorContext argument marshalling
// and its temp/backup storage (ScriptContext.cpp). Precompiled bytecode is rejected (Lua bytecode is
// unverified by design); an instruction-count hook bounds runaway loops. The Lua libraries that reach
// state outside the Lua state (io, os.*, dofile/loadfile/require/package, debug) are removed per
// context (lua_fixture.h).
#include "assert_crash.h"
#include "lua_fixture.h"
#include <stdint.h>
#include <stddef.h>

namespace
{
    void InstructionLimit(lua_State* L, lua_Debug*)
    {
        luaL_error(L, "instruction limit");
    }
}

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    MayhemFuzz::CrashOnAssert();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size == 0 || data[0] == 0x1b) // LUA_SIGNATURE: binary chunk
    {
        return -1;
    }
    AZStd::string script(reinterpret_cast<const char*>(data), size);
    AZ::ScriptContext context;
    context.SetErrorHook([](AZ::ScriptContext*, AZ::ScriptContext::ErrorType, const char*) {});
    MayhemFuzz::PrepareScriptContext(context);
    lua_sethook(context.NativeContext(), InstructionLimit, LUA_MASKCOUNT, 200000);
    context.Execute(script.c_str(), "fuzz", script.size());
    return 0;
}
