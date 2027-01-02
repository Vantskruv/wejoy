/*
    Source part of project WeJoy
    Copyright (C) 2023 Johannes Bergmark

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#pragma once

#include <lua.hpp>
#include <string_view>

#include <iostream>
#include <unordered_set>

namespace wejoy::lua_guard {

namespace detail {

inline int l_readonly_error(lua_State* L) {
    const char* key = lua_tostring(L, 2);
    return luaL_error(L, "Attempt to modify read-only field '%s'", key ? key : "<unknown>");
}

inline int l_readonly_len(lua_State* L) {
    lua_pushinteger(L, static_cast<lua_Integer>(lua_rawlen(L, lua_upvalueindex(1))));
    return 1;
}

inline int l_device_newindex(lua_State* L) {
    // if (lua_type(L, 2) == LUA_TSTRING)
    // {
    //   if(std::string_view(lua_tostring(L, 2)) == "event")
    //   {
    //     if (!lua_isfunction(L, 3) && !lua_isnil(L, 3)) {
    //         return luaL_error(L, "'event' must be a function or nil");
    //     }
    //     lua_pushvalue(L, 2);
    //     lua_pushvalue(L, 3);
    //     lua_rawset(L, lua_upvalueindex(1));
    //     return 0;
    //   }
    //   else if(std::string_view(lua_tostring(L, 2)) == "disconnected")
    //   {
    //     if (!lua_isfunction(L, 3) && !lua_isnil(L, 3)) {
    //         return luaL_error(L, "'disconnected' must be a function or nil");
    //     }
    //     lua_pushvalue(L, 2);
    //     lua_pushvalue(L, 3);
    //     lua_rawset(L, lua_upvalueindex(1));
    //     return 0;
    //   }
    // }
    const char* key = lua_tostring(L, 2);
    return luaL_error(L, "Attempt to modify read-only device field '%s'", key ? key : "<unknown>");
}

inline int l_global_newindex(lua_State* L) {
    // Stack: 1 = _G, 2 = key, 3 = value | Upvalue 1 = WEJOY_CONSTANTS table
    if (lua_type(L, 2) == LUA_TSTRING) {
        lua_pushvalue(L, 2);
        lua_rawget(L, lua_upvalueindex(1));
        bool is_constant = !lua_isnil(L, -1);
        lua_pop(L, 1);

        if (is_constant) {
            return luaL_error(L, "Cannot overwrite built-in WeJoy constant '%s'", lua_tostring(L, 2));
        }
    }
    lua_rawset(L, 1); // Allow user scripts to create their own globals
    return 0;
}

inline int l_global_index(lua_State* L)
{
    // arg 1 = _G, arg 2 = key name being looked up
    const char* key = lua_tostring(L, 2);

    lua_pushvalue(L, lua_upvalueindex(1)); // WEJOY_CONSTANTS
    lua_pushvalue(L, 2);                   // key
    lua_gettable(L, -2);                   // WEJOY_CONSTANTS[key]

    if (lua_isnil(L, -1))
    {
        return luaL_error(L, "Unknown global or key constant '%s'", key ? key : "<unknown>");
    }
    return 1; // return the found constant value
}

inline void push_constants_table(lua_State* L) {
    if (lua_getfield(L, LUA_REGISTRYINDEX, "WEJOY_CONSTANTS") != LUA_TTABLE) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, LUA_REGISTRYINDEX, "WEJOY_CONSTANTS");
    }
}

} // namespace detail

// 1. Register a read-only global constant (e.g., BTN_TRIGGER, ABS_X, UNKNOWN_0x12c)
inline void register_constant(lua_State* L, const char* name, lua_Integer value) {
    detail::push_constants_table(L); // [-1] = WEJOY_CONSTANTS
    lua_pushinteger(L, value);
    lua_setfield(L, -2, name);
    lua_pop(L, 1);
}

// 2. Call once after registering all constants and before running the user's Lua script
inline void protect_globals(lua_State* L) {
    lua_pushglobaltable(L);          // [-1] = _G
    lua_newtable(L);                 // [-1] = metatable, [-2] = _G

    detail::push_constants_table(L); // [-1] = WEJOY_CONSTANTS
    lua_pushcclosure(L, detail::l_global_index, 1);
    lua_setfield(L, -2, "__index");  // _G.__index = WEJOY_CONSTANTS

    detail::push_constants_table(L); // [-1] = WEJOY_CONSTANTS (upvalue 1)
    lua_pushcclosure(L, detail::l_global_newindex, 1);
    lua_setfield(L, -2, "__newindex");

    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");

    lua_setmetatable(L, -2);
    lua_pop(L, 1);                   // Pop _G
}

// 3. Replaces the table at the top of the stack with a fully read-only proxy (great for buttons/axes/rels)
inline void make_table_readonly(lua_State* L) {
    // Stack: [-1] = real_table
    lua_newtable(L);                 // [-1] = proxy, [-2] = real_table
    lua_newtable(L);                 // [-1] = metatable, [-2] = proxy, [-3] = real_table

    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "__index");

    lua_pushcfunction(L, detail::l_readonly_error);
    lua_setfield(L, -2, "__newindex");

    lua_pushvalue(L, -3);
    lua_pushcclosure(L, detail::l_readonly_len, 1);
    lua_setfield(L, -2, "__len");

    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");

    lua_setmetatable(L, -2);
    lua_remove(L, -2);               // Leave proxy on top of stack
}

// 4. Replaces the device table at the top of the stack with a proxy that only allows writing `.event`
inline void make_device_table_protected(lua_State* L) {
    // Stack: [-1] = real_device_table
    lua_newtable(L);                 // [-1] = proxy, [-2] = real_device_table
    lua_newtable(L);                 // [-1] = metatable, [-2] = proxy, [-3] = real_device_table

    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "__index");

    lua_pushvalue(L, -3);
    lua_pushcclosure(L, detail::l_device_newindex, 1);
    lua_setfield(L, -2, "__newindex");

    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");

    lua_setmetatable(L, -2);
    lua_remove(L, -2);               // Leave proxy on top of stack
}

} // namespace wejoy::lua_guard

