// SPDX-License-Identifier: MIT
#include <dmsdk/sdk.h>
#include <bind/lua_api.h>

namespace {
ExtensionResult Initialize(ExtensionParams* params) {
    auto* L = static_cast<lua_State*>(ContextRegistryGetByHash(ExtensionParamsGetContextRegistry(params),
                                                               dmHashString64(LUA_CONTEXT_NAME)));
    if (!L)
        return EXTENSION_RESULT_INIT_ERROR;
    DM_LUA_STACK_CHECK(L, 0);
    Edgar::Bind::Register(L);
    return EXTENSION_RESULT_OK;
}

#if defined(DM_DECLARE_EXTENSION_3)
ExtensionResult RegisterExtension(HExtension extension) {
    ExtensionSetInitializeFn(extension, Initialize);
    return EXTENSION_RESULT_OK;
}
#endif
} // namespace

#if defined(DM_DECLARE_EXTENSION_3)
DM_DECLARE_EXTENSION(EdgarExt, RegisterExtension, nullptr);
#else
// Defold 1.14.1 accepts only the eight-argument registration form.
DM_DECLARE_EXTENSION(EdgarExt, "EdgarExt", nullptr, nullptr, Initialize, nullptr, nullptr, nullptr);
#endif
