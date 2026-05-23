// Runtime Overlay debug extension
#if !defined(DM_RELEASE) && !defined(DM_HEADLESS) && !defined(DM_DEBUG)
#define DM_DEBUG
#endif

#define MODULE_NAME RuntimeOverlay
#define LIB_NAME "runtime_overlay"

#include <dmsdk/sdk.h>

#include <assert.h>
#include <string.h>

#if defined(DM_DEBUG)
namespace dmRuntimeOverlay
{
    struct Context
    {
        bool                    m_Initialized;
        bool                    m_Enabled;
        dmGameObject::HRegister m_Register;
        dmGraphics::HContext    m_GraphicsContext;
        uint64_t                m_Frame;
    };

    static Context g_Context;

    static void ResetContext()
    {
        memset(&g_Context, 0, sizeof(g_Context));
        g_Context.m_Enabled = true;
    }

    static int SetEnabled(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        g_Context.m_Enabled = lua_toboolean(L, 1) != 0;
        return 0;
    }

    static int IsEnabled(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 1);
        lua_pushboolean(L, g_Context.m_Enabled);
        return 1;
    }

    static int Toggle(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 1);
        g_Context.m_Enabled = !g_Context.m_Enabled;
        lua_pushboolean(L, g_Context.m_Enabled);
        return 1;
    }

    static const luaL_reg ModuleMethods[] =
    {
        {"set_enabled", SetEnabled},
        {"is_enabled",  IsEnabled},
        {"toggle",      Toggle},
        {0, 0}
    };

    static void LuaInit(lua_State* L)
    {
        int top = lua_gettop(L);
        luaL_register(L, LIB_NAME, ModuleMethods);
        lua_pop(L, 1);
        assert(top == lua_gettop(L));
    }

    static dmExtension::Result AppInitialize(dmExtension::AppParams* params)
    {
        ResetContext();
        g_Context.m_Register = dmEngine::GetGameObjectRegister(params);
        g_Context.m_Initialized = true;
        dmLogInfo("Runtime Overlay initialized (debug, enabled=%s)", g_Context.m_Enabled ? "true" : "false");
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Initialize(dmExtension::Params* params)
    {
        LuaInit(params->m_L);
        g_Context.m_GraphicsContext = (dmGraphics::HContext)ExtensionParamsGetContextByName((ExtensionParams*)params, "graphics");
        dmLogInfo("Registered %s extension", LIB_NAME);
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result AppFinalize(dmExtension::AppParams* params)
    {
        (void)params;
        ResetContext();
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Finalize(dmExtension::Params* params)
    {
        (void)params;
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result OnUpdate(dmExtension::Params* params)
    {
        (void)params;
        if (g_Context.m_Initialized && g_Context.m_Enabled)
        {
            ++g_Context.m_Frame;
        }
        return dmExtension::RESULT_OK;
    }

    static void OnEvent(dmExtension::Params* params, const dmExtension::Event* event)
    {
        (void)params;
        (void)event;
    }
}

DM_DECLARE_EXTENSION(MODULE_NAME, LIB_NAME,
    dmRuntimeOverlay::AppInitialize,
    dmRuntimeOverlay::AppFinalize,
    dmRuntimeOverlay::Initialize,
    dmRuntimeOverlay::OnUpdate,
    dmRuntimeOverlay::OnEvent,
    dmRuntimeOverlay::Finalize)

#else

namespace dmRuntimeOverlayNoop
{
    static dmExtension::Result Initialize(dmExtension::Params* params)
    {
        (void)params;
        dmLogInfo("Registered %s extension (noop release/headless; Lua module not registered)", LIB_NAME);
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Finalize(dmExtension::Params* params)
    {
        (void)params;
        return dmExtension::RESULT_OK;
    }
}

DM_DECLARE_EXTENSION(MODULE_NAME, LIB_NAME,
    0,
    0,
    dmRuntimeOverlayNoop::Initialize,
    0,
    0,
    dmRuntimeOverlayNoop::Finalize)

#endif

#undef LIB_NAME
#undef MODULE_NAME
