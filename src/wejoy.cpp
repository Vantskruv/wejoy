#include "wejoy.hpp"
#include <atomic>
#include <iostream>
#include <chrono>
#include <thread>
#include <unordered_set>
#include <mutex>
#include <unistd.h> //sleep
#include <cstring>
#include "wejoy_lua_guard.hpp"
#include "inputcodes.hpp"

extern "C" {
# include <lua.h>
# include <lauxlib.h>
# include <lualib.h>
}



WeJoy::WeJoy(const std::string& filename)
{
  L = luaL_newstate();
  luaL_openlibs(L);
  wejoy::lua_guard::protect_globals(L);
  init_lua_global_codes();

  if(luaL_loadfile(L, filename.c_str()) || lua_pcall(L, 0, 0, 0))
  {
    const std::string e = lua_tostring(L, -1);
    lua_close(L);
    L = nullptr;
    throw std::runtime_error("Failed loading lua script: " + e);
  }

  populate_hardware_devices();
  populate_virtual_devices();

  register_hardware_devices();
  register_virtual_devices();
}

WeJoy::~WeJoy()
{
  if(L) lua_close(L);
}

void WeJoy::init_lua_global_codes()
{
  const auto& codes = InputCodes::instance();
  for(const auto& [code, name] : codes.type_map()) wejoy::lua_guard::register_constant(L, name.c_str(), code);
  for(const auto& [code, name] : codes.key_map()) wejoy::lua_guard::register_constant(L, name.c_str(), code);
  for(const auto& [code, name] : codes.abs_map()) wejoy::lua_guard::register_constant(L, name.c_str(), code);
  for(const auto& [code, name] : codes.rel_map()) wejoy::lua_guard::register_constant(L, name.c_str(), code);
  for(const auto& [code, name] : codes.msc_map()) wejoy::lua_guard::register_constant(L, name.c_str(), code);

  wejoy::lua_guard::register_constant(L, "BUS_USB", BUS_USB);
  wejoy::lua_guard::register_constant(L, "BUS_BLUETOOTH", BUS_BLUETOOTH);
  wejoy::lua_guard::register_constant(L, "BUS_VIRTUAL", BUS_VIRTUAL);
}

void WeJoy::reset_stop()
{
  std::lock_guard<std::mutex> lock(m_mtx_signal);
  if(m_running.load()) throw std::logic_error("reset_stop() called while run() is active");
  m_exit_signal = false;
}

void WeJoy::stop()
{
  std::lock_guard<std::mutex> lock(m_mtx_signal);
  m_exit_signal = true;
  m_cv_signal.notify_one();
}

void WeJoy::run()
{
  std::unique_lock<std::mutex> lock(m_mtx_signal);

  // Initialize epoller
  std::vector<int> fd_joy_list;
  fd_joy_list.resize(m_hardware_devices.size());
  for(size_t i=0; i<m_hardware_devices.size(); ++i) fd_joy_list[i] = m_hardware_devices[i]->get_fd();
  m_epoller = std::make_unique<EPoller>(fd_joy_list);
  m_epoller->on_disconnect([this](DeviceIndex device_index)
  {
    has_disconnected(device_index);
  });



  //Start threads, obviously
  m_running.store(true, std::memory_order_release);
  std::thread physical_joysticks_reconnect_thread;
  std::thread physical_joysticks_thread;

  auto cleanup = [&]
  {
    m_running.store(false, std::memory_order_release);
    if(physical_joysticks_reconnect_thread.joinable()) physical_joysticks_reconnect_thread.join();
    if(physical_joysticks_thread.joinable()) physical_joysticks_thread.join();
    m_epoller.reset();
  };

  try
  {
    physical_joysticks_reconnect_thread = std::thread(&WeJoy::check_reconnected_thread, this);
    physical_joysticks_thread = std::thread(&WeJoy::update_hardware_thread, this);
  }
  catch (const std::system_error& e)      // errno-backed failures (thread creation, mutex, etc.)
  {
    std::cerr << "SYSTEM ERROR: " << e.what() << " (code " << e.code().value() << ")\n";
    cleanup();
    return;
  }
  catch (const std::exception& e)         // everything else standard
  {
    std::cerr << "ERROR: " << e.what() << '\n';
    cleanup();
  }
  catch (...)                             // truly unknown
  {
    std::cerr << "UNKNOWN ERROR\n";
    cleanup();
  }

  for(size_t device_index = 0; device_index < m_hardware_devices.size(); ++device_index)
  {
    dispatch_connected_event(device_index);
  }

  // Wait for termination signal
  m_cv_signal.wait(lock, [&] { return m_exit_signal;});
  // m_mtx_signal lock is automatically aquired
  m_running.store(false, std::memory_order_release);

  std::cout << "\nClosing threads ...\n";
  cleanup();
}

void WeJoy::has_disconnected(DeviceIndex device_index)
{
  std::cout << "Device " << m_hardware_devices[device_index]->get_os_name() << " has disconnected.\n";
  std::lock_guard<std::mutex> lock(m_mtx_disconnected_hardware_devices);
  m_hardware_devices[device_index]->close_device();
  dispatch_disconnected_event(device_index);
  m_disconnected_hardware_devices.push_back(device_index);
}

void WeJoy::dispatch_connected_event(DeviceIndex device_index)
{
  if(m_hardware_lua_callbacks[device_index].connected_ref == LUA_NOREF) return;
  lua_rawgeti(L, LUA_REGISTRYINDEX, m_hardware_lua_callbacks[device_index].connected_ref);
  if(lua_pcall(L, 0, 0, 0) != LUA_OK) //Lua handle, number of arguments, number of return values, error code
  {
    std::cerr << "ERROR: When calling connected function: " << lua_tostring(L, -1) << "\n"; 
    lua_pop(L, 1);
  }
}

void WeJoy::dispatch_disconnected_event(DeviceIndex device_index)
{
  if(m_hardware_lua_callbacks[device_index].disconnected_ref == LUA_NOREF) return;
  lua_rawgeti(L, LUA_REGISTRYINDEX, m_hardware_lua_callbacks[device_index].disconnected_ref);
  if(lua_pcall(L, 0, 0, 0) != LUA_OK) //Lua handle, number of arguments, number of return values, error code
  {
    std::cerr << "ERROR: When calling disconnected function: " << lua_tostring(L, -1) << "\n"; 
    lua_pop(L, 1);
  }
}

void WeJoy::dispatch_reconnected_event(DeviceIndex device_index)
{
  if(m_hardware_lua_callbacks[device_index].reconnected_ref == LUA_NOREF) return;
  lua_rawgeti(L, LUA_REGISTRYINDEX, m_hardware_lua_callbacks[device_index].reconnected_ref);
  if(lua_pcall(L, 0, 0, 0) != LUA_OK) //Lua handle, number of arguments, number of return values, error code
  {
    std::cerr << "ERROR: When calling reconnected function: " << lua_tostring(L, -1) << "\n"; 
    lua_pop(L, 1);
  }
}


void WeJoy::dispatch_event(DeviceIndex device_index, const input_event& event)
{
  if(m_hardware_lua_callbacks[device_index].event_ref == LUA_NOREF) return;
  lua_rawgeti(L, LUA_REGISTRYINDEX, m_hardware_lua_callbacks[device_index].event_ref);
  lua_pushinteger(L, event.type);
  lua_pushinteger(L, event.code);
  lua_pushinteger(L, event.value);
  if(lua_pcall(L, 3, 0, 0) != LUA_OK) //Lua handle, number of arguments, number of return values, error code
  {
    std::cerr << "ERROR: When calling event function: " << lua_tostring(L, -1) << "\n"; 
    lua_pop(L, 1);
  }
}

void WeJoy::update_hardware_thread()
{
  input_event event;
  std::vector<DeviceIndex> ready_devices;
  std::vector<input_event> event_frames;
  while(m_running.load(std::memory_order_acquire))
  {
    if(m_epoller->wait(ready_devices) == EPoller::EWaitResult::Ready)
    {
      for(DeviceIndex device_index : ready_devices)
      {
        HardwareDevice* hwdev = m_hardware_devices[device_index].get();
        if(auto r = hwdev->read_device(&event_frames); r == HardwareDevice::DeviceReadResult::Frame)
        {
          for(const auto& ev : event_frames) dispatch_event(device_index, ev);
        }
      }
    }
  }//while
}

// Netlink uevent alternative considered.
void WeJoy::check_reconnected_thread()
{
  while(m_running.load(std::memory_order_acquire))
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::vector<DeviceIndex> to_check;
    {
      std::lock_guard<std::mutex> lock(m_mtx_disconnected_hardware_devices);
      to_check = m_disconnected_hardware_devices;
    }

    for(DeviceIndex device_index : to_check)
    {
      HardwareDevice* hwdev = m_hardware_devices[device_index].get();
      if(access(hwdev->get_device_path().c_str(), F_OK) != 0) continue;
      if(!hwdev->open_device(hwdev->get_device_path())) continue;
      try
      {
        if(!m_epoller->set_device(hwdev->get_fd(), device_index))
        {
          hwdev->close_device();
          continue;
        }
      }
      catch(...)
      {
        hwdev->close_device();
        continue;
      }

      std::lock_guard<std::mutex> lock(m_mtx_disconnected_hardware_devices);
      m_disconnected_hardware_devices.erase(
          std::remove(m_disconnected_hardware_devices.begin(), m_disconnected_hardware_devices.end(), device_index), 
          m_disconnected_hardware_devices.end());
      dispatch_reconnected_event(device_index);
    }
  }
}


//Called from user via lua script
int WeJoy::l_get_hardware_key_status(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::KeyValue value = hwdev->get_key_status(code);
  lua_pushinteger(L, value);
  return 1;
}


//Called from user via lua script
int WeJoy::l_get_hardware_rel_status(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = hwdev->get_rel_status(code);
  lua_pushinteger(L, value);
  return 1;
}


//Called from user via lua script
int WeJoy::l_get_hardware_abs_status(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = hwdev->get_abs_status(code);
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_hardware_abs_min(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = hwdev->get_abs_info(code).minimum;
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_hardware_abs_max(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = hwdev->get_abs_info(code).maximum;
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_hardware_num_key(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = hwdev->get_num_key();
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_hardware_num_abs(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = hwdev->get_num_abs();
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_hardware_num_rel(lua_State* L)
{
  HardwareDevice* hwdev = static_cast<HardwareDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = hwdev->get_num_rel();
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_abs_min(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  VirtualDevice::AxisValue value = vdev->get_abs_info(code).minimum;
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_abs_max(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  VirtualDevice::AxisValue value = vdev->get_abs_info(code).maximum;
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_num_key(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = vdev->get_num_key();
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_num_abs(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = vdev->get_num_abs();
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_num_rel(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  size_t value = vdev->get_num_rel();
  lua_pushinteger(L, value);
  return 1;
}


//Called from user via lua script
int WeJoy::l_send_virtual_key_event(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) lua_tointeger(L, 1);
  HardwareDevice::KeyValue value = (HardwareDevice::KeyValue) lua_tointeger(L, 2);
  vdev->send_key_event(code, value);
  return 0;
}

//Called from user via lua script
int WeJoy::l_send_virtual_abs_event(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code type = (InputCodes::Code) lua_tointeger(L, 1);
  HardwareDevice::AxisValue value = (HardwareDevice::AxisValue) lua_tointeger(L, 2);
  vdev->send_abs_event(type, value);
  return 0;
}

//Called from user via lua script
int WeJoy::l_send_virtual_rel_event(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code type = (InputCodes::Code) lua_tointeger(L, 1);
  HardwareDevice::AxisValue value = (HardwareDevice::AxisValue) lua_tointeger(L, 2);
  vdev->send_rel_event(type, value);
  return 0;
}


//Called from user via lua script
int WeJoy::l_get_virtual_key_status(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::KeyValue value = vdev->get_key_status(code);
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_abs_status(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = vdev->get_abs_status(code);
  lua_pushinteger(L, value);
  return 1;
}

//Called from user via lua script
int WeJoy::l_get_virtual_rel_status(lua_State* L)
{
  VirtualDevice* vdev = static_cast<VirtualDevice*>(lua_touserdata(L, lua_upvalueindex(1)));
  InputCodes::Code code = (InputCodes::Code) luaL_checkinteger(L, 1);
  HardwareDevice::AxisValue value = vdev->get_rel_status(code);
  lua_pushinteger(L, value);
  return 1;	
}


void WeJoy::populate_hardware_devices()
{

  struct DeviceEntry
  {
    std::string name;
    std::string path;
  };

  std::vector<DeviceEntry> device_entries;
  std::unordered_set<std::string> seen_names;
  std::unordered_set<std::string> seen_paths;

  lua_getglobal(L, m_slua_devices_table_name);

  if(lua_isnil(L, -1))
  {
    lua_pop(L, 1);
    return;
  }

  if(!lua_istable(L, -1)) throw std::runtime_error("ERROR: '" + std::string(m_slua_devices_table_name) + "' is not a table.");

  lua_pushnil(L); // First key
  while(lua_next(L, -2)) // Pushes key, then value on top of the table
  {
    if(!lua_isstring(L, -2)) throw std::runtime_error("ERROR: invalid key name in '" + std::string(m_slua_devices_table_name) + "' table.");

    DeviceEntry dev_entry;
    dev_entry.name = lua_tostring(L, -2);
    if(!is_valid_identifier(dev_entry.name))
    {
      throw std::runtime_error("ERROR: invalid format of device name '" + dev_entry.name + "' (only letters, digits and '_' is allowed).");
    }

    lua_getfield(L, -1, "path");
    if(!lua_isstring(L, -1)) throw std::runtime_error("ERROR: device '" + dev_entry.name + "' missing key 'path'.");

    dev_entry.path = lua_tostring(L, -1);
    device_entries.emplace_back(std::move(dev_entry));
    lua_pop(L, 1); // Pop next
    lua_pop(L, 1); // Pop next
  }
  lua_pop(L, 1); // Pop devices table

  
  for(unsigned int idx = 0; idx<device_entries.size(); idx++)
  {
    const DeviceEntry& e = device_entries[idx];
    if(e.name.empty() || seen_names.count(e.name)) throw std::runtime_error("ERROR: duplicate or empty device name '" + e.name + "'.");
    seen_names.insert(e.name);

    if(e.path.empty() || seen_paths.count(e.path)) throw std::runtime_error("ERROR: duplicate or empty device path '" + e.path + "'.");
    seen_paths.insert(e.path);


    std::unique_ptr<HardwareDevice> hwdev = std::make_unique<HardwareDevice>(e.path);
    if(!hwdev->is_open())
    {
      m_hardware_devices.clear();
      throw std::runtime_error("ERROR: Failed opening device: " + e.path);
    }
    hwdev->set_name(e.name);
    m_hardware_devices.push_back(std::move(hwdev));
  }
}

void WeJoy::populate_virtual_devices()
{

  struct VirtualDeviceEntry
  {
    std::string name;
    std::string osname;
    std::optional<HardwareDevice::DeviceId> productid;
    std::optional<HardwareDevice::DeviceId> vendorid;
    std::optional<uint32_t> version;
    std::optional<int> bustype;
    std::vector<InputCodes::Code> keys;
    std::vector<InputCodes::Code> rels;
    std::vector<VirtualDevice::ABSData> abs;
  };

  std::vector<VirtualDeviceEntry> virtual_device_entries;

  lua_getglobal(L, m_slua_virtualdevices_table_name);

  if(lua_isnil(L, -1))
  {
    lua_pop(L, 1);
    return;
  }

  if(!lua_istable(L, -1)) 
  {
    lua_pop(L, 1);
    throw std::runtime_error("ERROR: '" + std::string(m_slua_virtualdevices_table_name) + "' is not a table.");
  }

  lua_pushnil(L); // First key
  while(lua_next(L, -2)!=0)
  {
    if(!lua_isstring(L, -2))
    {
      lua_pop(L, 2);
      lua_pop(L, 1);
      throw std::runtime_error("ERROR: invalid key name in '" + std::string(m_slua_virtualdevices_table_name) + "'table.");
    }

    VirtualDeviceEntry vdev_entry;
    vdev_entry.name = lua_tostring(L, -2);
    if(!is_valid_identifier(vdev_entry.name))
    {
      lua_pop(L, 1);
      lua_pop(L, 2);
      lua_pop(L, 1);
      throw std::runtime_error("ERROR: invalid format of virtual device name '" + vdev_entry.name + "' (only letters, digits and '_' is allowed).");
    }

    lua_getfield(L, -1, "osname");
    if(!lua_isstring(L, -1))
    {
      lua_pop(L, 1);
      lua_pop(L, 2);
      lua_pop(L, 1);
      throw std::runtime_error("ERROR: virtual device '" + vdev_entry.name + "' missing key 'osname'.");
    }
    vdev_entry.osname = lua_tostring(L, -1);
    lua_pop(L, 1); // Pop description

    lua_getfield(L, -1, "productid");
    vdev_entry.productid = lua_isinteger(L, -1) ? std::optional<VirtualDevice::DeviceId>(lua_tointeger(L, -1)) : std::nullopt;
    lua_pop(L, 1); // Pop productid

    lua_getfield(L, -1, "vendorid");
    vdev_entry.vendorid = lua_isinteger(L, -1) ? std::optional<VirtualDevice::DeviceId>(lua_tointeger(L, -1)) : std::nullopt;
    lua_pop(L, 1); // Pop vendorid

    lua_getfield(L, -1, "version");
    vdev_entry.version = lua_isinteger(L, -1) ? std::optional<uint32_t>(lua_tointeger(L, -1)) : std::nullopt;
    lua_pop(L, 1); // Pop version

    lua_getfield(L, -1, "bustype");
    vdev_entry.bustype = lua_isinteger(L, -1) ? std::optional<uint32_t>(lua_tointeger(L, -1)) : std::nullopt;
    lua_pop(L, 1); // Pop bustype

    lua_getfield(L, -1, "keys");
    try{ vdev_entry.keys = WeJoy::read_int_vector<InputCodes::Code>(L, lua_gettop(L)); }
    catch(const std::runtime_error& e) { throw std::runtime_error(std::string(m_slua_virtualdevices_table_name) + "." + vdev_entry.name + ".keys: " + e.what()); }
    lua_pop(L, 1); // Pop buttons

    lua_getfield(L, -1, "rels");
    try{ vdev_entry.rels = WeJoy::read_int_vector<InputCodes::Code>(L, lua_gettop(L)); }
    catch(const std::runtime_error& e) { throw std::runtime_error(std::string(m_slua_virtualdevices_table_name) + "." + vdev_entry.name + ".rels: " + e.what()); }
    lua_pop(L, 1); // Pop rels
    
    lua_getfield(L, -1, "abs");
    std::vector<VirtualDevice::ABSData> labsdata;
    if(lua_istable(L, -1))
    {
      int idx = lua_gettop(L);
      lua_pushnil(L);
      while(lua_next(L, idx)!=0)
      {
        if(!lua_istable(L, -1))
        {
          lua_pop(L, 1);
          continue;
        }
        VirtualDevice::ABSData absdata;
        lua_getfield(L, -1, "code");
        if(lua_isinteger(L, -1)) absdata.code = static_cast<InputCodes::Code>(lua_tointeger(L, -1));
        else
        {
          throw std::runtime_error("ERROR: Wrong format of abs axis code in '" + std::string(m_slua_virtualdevices_table_name) + "'table.");
        }
        lua_pop(L, 1); // Pop code
                       //
        lua_getfield(L, -1, "min");
        absdata.absinfo.minimum = lua_isinteger(L, -1) ? static_cast<int32_t>(lua_tointeger(L, -1)) : -32767;
        lua_pop(L, 1); // Pop min
        lua_getfield(L, -1, "max");
        absdata.absinfo.maximum = lua_isinteger(L, -1) ? static_cast<int32_t>(lua_tointeger(L, -1)) : 32767;
        lua_pop(L, 1); // Pop max
        lua_getfield(L, -1, "fuzz");
        absdata.absinfo.fuzz = lua_isinteger(L, -1) ? static_cast<int32_t>(lua_tointeger(L, -1)) : 0;
        lua_pop(L, 1); // Pop fuzz
        lua_getfield(L, -1, "flat");
        absdata.absinfo.flat = lua_isinteger(L, -1) ? static_cast<int32_t>(lua_tointeger(L, -1)) : 0;
        lua_pop(L, 1); // Pop flat

        lua_pop(L, 1); // Pop abs element
        
        vdev_entry.abs.emplace_back(std::move(absdata));
      }
    }
    virtual_device_entries.emplace_back(std::move(vdev_entry));
    lua_pop(L, 1); // Pop abs table
    lua_pop(L, 1); // Pop found virtual device table
  }

  std::unordered_set<std::string> seen_names;
  std::unordered_set<std::string> seen_descriptions;

  for(const auto& e : virtual_device_entries)
  {
    if(e.name.empty() || seen_names.count(e.name))
    {
      throw std::runtime_error("ERROR: duplicate or empty virtual device name '" + e.name + "'.");
    }
    seen_names.insert(e.name);

    if(e.osname.empty() || seen_descriptions.count(e.osname))
    {
      throw std::runtime_error("ERROR: duplicate or empty virtual device osname '" + e.osname + "'.");
    }
    seen_descriptions.insert(e.osname);

    std::unique_ptr<VirtualDevice> vdev;
    try
    {
      vdev = std::make_unique<VirtualDevice>
      (
        e.name,
        e.osname,
        e.keys,
        e.abs,
        e.rels,
        e.vendorid,
        e.productid,
        e.version,
        e.bustype
      );
    }
    catch(const std::runtime_error& error)
    {
      throw std::runtime_error("ERROR: Failed to create virtual device " + e.osname + ". " + error.what());
    }

    m_virtual_devices.push_back(std::move(vdev));
  }
}


void WeJoy::register_hardware_device_table(HardwareDevice* hwdev)
{
  const std::string& name = hwdev->get_name();

  lua_getfield(L, -1, name.c_str());

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_key_status, 1);
  lua_setfield(L, -2, "get_key_status");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_abs_status, 1);
  lua_setfield(L, -2, "get_abs_status");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_rel_status, 1);
  lua_setfield(L, -2, "get_rel_status");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_abs_min, 1);
  lua_setfield(L, -2, "get_abs_min");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_abs_max, 1);
  lua_setfield(L, -2, "get_abs_max");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_num_key, 1);
  lua_setfield(L, -2, "get_num_key");

  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_num_abs, 1);
  lua_setfield(L, -2, "get_num_abs");
  
  lua_pushlightuserdata(L, hwdev);
  lua_pushcclosure(L, WeJoy::l_get_hardware_num_rel, 1);
  lua_setfield(L, -2, "get_num_rel");



  // Helper to push a 1-based Lua array of event codes onto the device table at index -2
  auto push_code_array = [this](const char* field_name, const std::vector<InputCodes::Code>& codes)
  {
    lua_createtable(L, static_cast<int>(codes.size()), 0); // Pre-allocates array slots
    lua_Integer idx = 1; // Lua arrays are 1-indexed by convention
    for (InputCodes::Code code : codes)
    {
      lua_pushinteger(L, static_cast<lua_Integer>(code));
      lua_rawseti(L, -2, idx++); // Pops the integer and sets array[idx] = code
    }
    wejoy::lua_guard::make_table_readonly(L);
    lua_setfield(L, -2, field_name); // Pops the array and sets device[field_name] = array
  };

  push_code_array("keys",    hwdev->get_device_key_codes());
  push_code_array("axes",    hwdev->get_device_abs_codes());
  push_code_array("rels",    hwdev->get_device_rel_codes());

  wejoy::lua_guard::make_device_table_protected(L);
  lua_setfield(L, -2, name.c_str());
}

void WeJoy::register_found_hardware_device_event_functions(DeviceIndex device_index) {
  HardwareDevice* device = m_hardware_devices[device_index].get();
  const int base_top = lua_gettop(L);

  lua_getfield(L, -1, device->get_name().c_str());
  if (lua_istable(L, -1)) m_hardware_lua_callbacks[device_index] = HardwareLuaCallbacks(L);
  lua_settop(L, base_top); // restores stack cleanly whether table existed or not
}

void WeJoy::register_hardware_devices()
{
  lua_getglobal(L, m_slua_devices_table_name);
  for(const auto& device : m_hardware_devices)
  {
    register_hardware_device_table(device.get());
  }

  wejoy::lua_guard::make_table_readonly(L);
  lua_setglobal(L, m_slua_devices_table_name);
  lua_getglobal(L, m_slua_devices_table_name);

  m_hardware_lua_callbacks.resize(m_hardware_devices.size());
  for(size_t i=0; i<m_hardware_devices.size(); ++i)
  {
    register_found_hardware_device_event_functions(i);
  }
  
  lua_pop(L, 1); // pop devices
}

void WeJoy::register_virtual_device_table(VirtualDevice* vdev)
{
  const std::string& name = vdev->get_name();

  lua_getfield(L, -1, name.c_str());

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_key_status, 1);
  lua_setfield(L, -2, "get_key_status");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_abs_status, 1);
  lua_setfield(L, -2, "get_abs_status");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_rel_status, 1);
  lua_setfield(L, -2, "get_rel_status");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_abs_min, 1);
  lua_setfield(L, -2, "get_abs_min");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_abs_max, 1);
  lua_setfield(L, -2, "get_abs_max");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_num_key, 1);
  lua_setfield(L, -2, "get_num_key");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_num_abs, 1);
  lua_setfield(L, -2, "get_num_abs");
  
  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_get_virtual_num_rel, 1);
  lua_setfield(L, -2, "get_num_rel");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_send_virtual_key_event, 1);
  lua_setfield(L, -2, "send_key_event");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_send_virtual_abs_event, 1);
  lua_setfield(L, -2, "send_abs_event");

  lua_pushlightuserdata(L, vdev);
  lua_pushcclosure(L, WeJoy::l_send_virtual_rel_event, 1);
  lua_setfield(L, -2, "send_rel_event");

  
  // Helper to push a 1-based Lua array of event codes onto the device table at index -2
  auto push_code_array = [this](const char* field_name, const std::vector<InputCodes::Code>& codes)
  {
    lua_createtable(L, static_cast<int>(codes.size()), 0); // Pre-allocates array slots
    lua_Integer idx = 1; // Lua arrays are 1-indexed by convention
    for (InputCodes::Code code : codes)
    {
      lua_pushinteger(L, static_cast<lua_Integer>(code));
      lua_rawseti(L, -2, idx++); // Pops the integer and sets array[idx] = code
    }
    wejoy::lua_guard::make_table_readonly(L);
    lua_setfield(L, -2, field_name); // Pops the array and sets device[field_name] = array
  };

  push_code_array("keys", vdev->get_device_key_codes());
  push_code_array("axes",    vdev->get_device_abs_codes());
  push_code_array("rels",    vdev->get_device_rel_codes());

  wejoy::lua_guard::make_device_table_protected(L);
  lua_setfield(L, -2, name.c_str());
}


void WeJoy::register_virtual_devices()
{
  lua_getglobal(L, m_slua_virtualdevices_table_name);
  for(const auto& device : m_virtual_devices)
  {
    register_virtual_device_table(device.get());
  }

  wejoy::lua_guard::make_table_readonly(L);
  lua_setglobal(L, m_slua_virtualdevices_table_name);
  lua_getglobal(L, m_slua_virtualdevices_table_name);

  lua_pop(L, 1); // pop virtualdevices
}


bool WeJoy::is_valid_identifier(const std::string& s)
{
    if (s.empty()) return false;
    if (!std::isalpha((unsigned char)s.front()) && s.front() != '_')
        return false;
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_')
            return false;
    return true;
}



// template <class OutT>
// std::vector<OutT> WeJoy::read_int_vector(lua_State* L, int idx)
// {
//   std::vector<OutT> vec;
//   if (!lua_istable(L, idx)) return vec;          // nil → empty vector
//
//   int n = lua_rawlen(L, idx);
//   vec.reserve(n);
//   for(int i = 1; i<=n; ++i)
//   {
//     lua_rawgeti(L, -1, i);
//     if (lua_isinteger(L, -1)) vec.push_back(static_cast<OutT>(lua_tointeger(L, -1)));
//     else throw std::runtime_error("Invalid value in table");
//     lua_pop(L, 1);
//   }
//
//   return vec;
// }


template <class OutT>
std::vector<OutT> WeJoy::read_int_vector(lua_State* L, int idx)
{
  std::vector<OutT> vec;
  if (!lua_istable(L, idx)) return vec;          // nil -> empty vector

  const int table_idx = lua_absindex(L, idx);
  const int n = static_cast<int>(lua_rawlen(L, table_idx));
  vec.reserve(n);

  for (int i = 1; i <= n; ++i)
  {
    lua_rawgeti(L, table_idx, i);
    if (!lua_isinteger(L, -1))
    {
      lua_pop(L, 1);
      throw std::runtime_error("Invalid value in table at index " + std::to_string(i));
    }
    vec.push_back(static_cast<OutT>(lua_tointeger(L, -1)));
    lua_pop(L, 1);
  }

  return vec;
}
