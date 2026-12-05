#include <jni.h>

#include <cstdlib>
#include <string>

#include "lua.h"
#include "lualib.h"
#include "luacode.h"

namespace {

std::string RunLuauSmokeTest() {
    lua_State* state = luaL_newstate();
    if (state == nullptr) {
        return "Luau VM allocation failed";
    }

    luaL_openlibs(state);

    static constexpr char source[] =
        "local answer: number = 40 + 2\n"
        "return answer\n";

    size_t bytecodeSize = 0;
    char* bytecode = luau_compile(source, sizeof(source) - 1, nullptr, &bytecodeSize);
    if (bytecode == nullptr) {
        lua_close(state);
        return "Luau compiler returned no bytecode";
    }

    const int loadStatus = luau_load(
        state,
        "@offline-runtime-smoke-test",
        bytecode,
        bytecodeSize,
        0
    );
    std::free(bytecode);

    if (loadStatus != LUA_OK) {
        const char* message = lua_tostring(state, -1);
        const std::string error = message != nullptr ? message : "unknown bytecode load error";
        lua_close(state);
        return "Luau bytecode load failed: " + error;
    }

    const int callStatus = lua_pcall(state, 0, 1, 0);
    if (callStatus != LUA_OK) {
        const char* message = lua_tostring(state, -1);
        const std::string error = message != nullptr ? message : "unknown runtime error";
        lua_close(state);
        return "Luau execution failed: " + error;
    }

    int isNumber = 0;
    const double answer = lua_tonumberx(state, -1, &isNumber);
    lua_close(state);

    if (!isNumber || answer != 42.0) {
        return "Luau VM returned an unexpected smoke-test result";
    }

    return "Luau VM ready";
}

}  // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_runLuauSmokeTest(JNIEnv* env, jclass) {
    const std::string result = RunLuauSmokeTest();
    return env->NewStringUTF(result.c_str());
}
