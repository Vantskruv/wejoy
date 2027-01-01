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
#include "hardwaredevice.hpp"
#include "virtualdevice.hpp"
#include <vector>
#include <atomic>
#include <condition_variable>
#include "epoller.hpp"

extern "C" {
# include <lua.h>
# include <lauxlib.h>
# include <lualib.h>
}

class WeJoy
{
  public:
    WeJoy(const std::string& filename);
    ~WeJoy();

    void reset_stop();
    void run();
    void stop();

    const std::vector<std::unique_ptr<VirtualDevice>>& get_virtual_devices() const { return m_virtual_devices; }
    const std::vector<std::unique_ptr<HardwareDevice>>& get_hardware_devices() const { return m_hardware_devices; }

  private:
    struct HardwareLuaCallbacks
    {
      int event_ref {LUA_NOREF};
      int connected_ref {LUA_NOREF};
      int disconnected_ref {LUA_NOREF};
      int reconnected_ref {LUA_NOREF};

      HardwareLuaCallbacks() = default;
      HardwareLuaCallbacks(lua_State* L)
      {
        lua_getfield(L, lua_gettop(L), "event");
        if (lua_isfunction(L, -1)) event_ref = luaL_ref(L, LUA_REGISTRYINDEX); // pops function
        else lua_pop(L, 1);

        lua_getfield(L, lua_gettop(L), "connected");
        if (lua_isfunction(L, -1)) connected_ref = luaL_ref(L, LUA_REGISTRYINDEX); // pops function
        else lua_pop(L, 1);

        lua_getfield(L, lua_gettop(L), "disconnected");
        if (lua_isfunction(L, -1)) disconnected_ref = luaL_ref(L, LUA_REGISTRYINDEX); // pops function
        else lua_pop(L, 1);

        lua_getfield(L, lua_gettop(L), "reconnected");
        if (lua_isfunction(L, -1)) reconnected_ref = luaL_ref(L, LUA_REGISTRYINDEX); // pops function
        else lua_pop(L, 1);
      }
    };
  
    using DeviceIndex = uint32_t;
    const char* m_slua_virtualdevices_table_name = "virtualdevices";
    const char* m_slua_devices_table_name = "devices";

    std::mutex m_mtx_signal;
    bool m_exit_signal {false};
    std::condition_variable m_cv_signal;
    std::atomic<bool> m_running{false};

    lua_State* L;
    std::vector<std::unique_ptr<HardwareDevice>>    m_hardware_devices;
    std::vector<std::unique_ptr<VirtualDevice>>     m_virtual_devices;
    std::vector<HardwareLuaCallbacks> m_hardware_lua_callbacks;

    std::unique_ptr<EPoller> m_epoller;
  
    std::mutex m_mtx_disconnected_hardware_devices;
    std::vector<DeviceIndex> m_disconnected_hardware_devices;

    // Threads for joystick events and the system loop.
    void update_hardware_thread();
    void check_reconnected_thread();

    // Helper functions
    void dispatch_event(DeviceIndex device_index, const input_event& event);
    void dispatch_connected_event(DeviceIndex device_index);
    void dispatch_disconnected_event(DeviceIndex device_index);
    void dispatch_reconnected_event(DeviceIndex device_index);


    // Functions called from lua script
    static int l_get_hardware_key_status(lua_State* L);
    static int l_get_hardware_rel_status(lua_State* L);
    static int l_get_hardware_abs_status(lua_State* L);
    static int l_get_hardware_abs_min(lua_State* L);
    static int l_get_hardware_abs_max(lua_State* L);
    static int l_get_hardware_num_key(lua_State* L);
    static int l_get_hardware_num_abs(lua_State* L);
    static int l_get_hardware_num_rel(lua_State* L);
    static int l_send_virtual_key_event(lua_State* L);
    static int l_send_virtual_abs_event(lua_State* L);
    static int l_send_virtual_rel_event(lua_State* L);
    static int l_get_virtual_key_status(lua_State* L);
    static int l_get_virtual_abs_status(lua_State* L);
    static int l_get_virtual_rel_status(lua_State* L);
    static int l_get_virtual_abs_min(lua_State* L);
    static int l_get_virtual_abs_max(lua_State* L);
    static int l_get_virtual_num_key(lua_State* L);
    static int l_get_virtual_num_abs(lua_State* L);
    static int l_get_virtual_num_rel(lua_State* L);



    // Functions for initializing global values, hardware and virtual devices
    void init_lua_global_codes();
    void populate_hardware_devices();
    void populate_virtual_devices();

    // Functions for adding hardware device functions to lua script
    void register_hardware_device_table(HardwareDevice* dev);
    void register_found_hardware_device_event_functions(DeviceIndex device_index);
    void register_hardware_devices();

    // Functions for adding virtual device functions to lua script
    void register_virtual_device_table(VirtualDevice* vdev);
    void register_virtual_devices();

    // Callback for when a hardware device disconnects
    void has_disconnected(DeviceIndex device_index);

    // Helper functions
    static bool is_valid_identifier(const std::string& s);

    template <class OutT>
    static std::vector<OutT> read_int_vector(lua_State* L, int idx);
};
