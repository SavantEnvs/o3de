#pragma once
// Shared by the lua_script harness and the oracle: the read-only BehaviorContext the fuzzed scripts
// call into, and PrepareScriptContext(), which binds it to a fresh ScriptContext and removes the Lua
// standard-library entry points whose effects live outside the Lua state, so each input's result
// depends only on that input.
#include <AzCore/Script/ScriptContext.h>
#include <AzCore/Script/lua/lua.h>
#include <AzCore/RTTI/BehaviorContext.h>
#include <AzCore/Math/MathReflection.h>
#include <AzCore/Math/Matrix4x4.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Math/Vector3.h>
#include <AzCore/std/string/string.h>

namespace MayhemFuzz
{
    struct FuzzCalls
    {
        AZ_TYPE_INFO(FuzzCalls, "{5D0F7E7B-3B8E-4C7A-9E2B-6A1D8C4E2F90}");
        AZ_CLASS_ALLOCATOR(FuzzCalls, AZ::SystemAllocator);

        static AZ::Matrix4x4 Combine(AZ::Matrix4x4 a, AZ::Matrix4x4 b, AZ::Matrix4x4 c, AZ::Matrix4x4 d,
            AZ::Transform e, AZ::Transform f, AZ::Vector3 g, AZ::Vector3 h)
        {
            return a * b * c * d * AZ::Matrix4x4::CreateFromTransform(e * f) * AZ::Matrix4x4::CreateTranslation(g + h);
        }
        static AZStd::string Join(AZStd::string a, AZStd::string b, AZStd::string c, AZStd::string d)
        {
            return a + b + c + d;
        }
        static float Sum(AZ::Vector3 a, AZ::Vector3 b, AZ::Vector3 c, AZ::Vector3 d, AZ::Vector3 e, AZ::Vector3 f)
        {
            return (a + b + c + d + e + f).GetLength();
        }
    };

    inline AZ::BehaviorContext* GetLuaBehavior()
    {
        static AZ::BehaviorContext* behavior = []
        {
            auto* b = new AZ::BehaviorContext();
            AZ::MathReflect(b);
            b->Class<FuzzCalls>("FuzzCalls")
                ->Method("Combine", &FuzzCalls::Combine)
                ->Method("Join", &FuzzCalls::Join)
                ->Method("Sum", &FuzzCalls::Sum);
            return b;
        }();
        return behavior;
    }

    // ScriptContext opens every Lua standard library (luaL_openlibs) and only removes package.loadlib.
    // What is left reaches state outside the lua_State, which a fresh ScriptContext per input does not
    // reset: io.* and os.remove/rename/tmpname/execute touch files and run commands, os.setlocale
    // changes the process-wide C locale, os.exit/os.getenv end or read the process, dofile/loadfile and
    // require/package.searchers read files and load shared objects. debug.sethook would drop the
    // instruction-count hook. All of those are removed; os keeps only the pure clock/time/difftime.
    // load() is limited to source text: like the harness's own check on the input, it must not
    // accept precompiled bytecode, which Lua does not verify.
    inline void SandboxLua(lua_State* L)
    {
        for (const char* name : { "io", "dofile", "loadfile", "require", "package", "debug" })
        {
            lua_pushnil(L);
            lua_setglobal(L, name);
        }
        lua_getglobal(L, "os");
        lua_newtable(L);
        for (const char* keep : { "clock", "time", "difftime" })
        {
            lua_getfield(L, -2, keep);
            lua_setfield(L, -2, keep);
        }
        lua_setglobal(L, "os");
        lua_pop(L, 1);
        luaL_dostring(L,
            "local l = load\n"
            "load = function(chunk, name, mode, ...)\n"
            "  if select('#', ...) > 0 then return l(chunk, name, 't', ...) end\n"
            "  return l(chunk, name, 't')\n"
            "end\n");
    }

    inline void PrepareScriptContext(AZ::ScriptContext& context)
    {
        context.BindTo(GetLuaBehavior());
        SandboxLua(context.NativeContext());
    }
}
