/* Lua 5.4 embedded entry point for Breeze OS. */
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

/* Library stubs for libraries we do not compile (no file system / OS layer). */
int luaopen_io(lua_State* state) { (void)state; return 0; }
int luaopen_os(lua_State* state) { (void)state; return 0; }
int luaopen_package(lua_State* state) { (void)state; return 0; }
int luaopen_debug(lua_State* state) { (void)state; return 0; }

static void open_libraries(lua_State* state) {
    luaL_requiref(state, LUA_GNAME, luaopen_base, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_COLIBNAME, luaopen_coroutine, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(state, 1);
    luaL_requiref(state, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(state, 1);
}

static const char* kScript =
    "print('Hello from Lua 5.4 on Breeze OS!')\n"
    "local t = {3, 1, 4, 1, 5, 9, 2, 6}\n"
    "local sum = 0\n"
    "for i, v in ipairs(t) do sum = sum + v end\n"
    "print('sum = ' .. sum)\n"
    "table.sort(t)\n"
    "print('sorted = ' .. table.concat(t, ','))\n"
    "print('pi = ' .. math.pi)\n"
    "print('sqrt(2) = ' .. math.sqrt(2))\n"
    "print('2^10 = ' .. 2^10)\n"
    "for i = 1, 3 do print('count ' .. i) end\n"
    "local ok, err = pcall(function() error('caught an error') end)\n"
    "print('pcall ok = ' .. tostring(ok) .. ', err = ' .. tostring(err))\n"
    "print('Breeze + Lua = ready')\n";

void _start(void) {
    lua_State* state = luaL_newstate();
    if (!state) {
        return;
    }
    open_libraries(state);
    if (luaL_dostring(state, kScript) != LUA_OK) {
        const char* message = lua_tostring(state, -1);
        lua_writestringerror("lua: ", 5);
        if (message) {
            unsigned int length = 0;
            while (message[length]) {
                ++length;
            }
            lua_writestringerror(message, length);
        }
        lua_writestringerror("\n", 1);
    }
    lua_close(state);
    /* exit(0) */
    __asm__ volatile("int $0x80" : : "a"(2), "b"(0) : "memory");
    for (;;) {
    }
}
