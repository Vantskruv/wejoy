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

#include "virtualdevice.hpp"
#include <cstring>               //memset
#include <libevdev-1.0/libevdev/libevdev.h>
#include <print>

VirtualDevice::VirtualDevice
(
 const std::string& _name,
 const std::string& _osname, 
 const std::vector<InputCodes::Code>& _keys, 
 const std::vector<ABSData>& _abs, 
 const std::vector<InputCodes::Code>& _rel, 
 const std::optional<DeviceId>& _vendorid, 
 const std::optional<DeviceId>& _productid,
 const std::optional<uint32_t>& _version,
 const std::optional<int>& _bustype
)
: name(_name), os_name(_osname)
{
  if(_name.empty()) throw std::runtime_error("Empty name in virtual device");
  if(_osname.empty()) throw std::runtime_error("Empty osname in virtual device " + name);

  //Create and initialize the device
  vendorid = _vendorid.value_or(0x1209);
  productid = _productid.has_value() ? _productid.value() : ++static_deviceid;

  struct uinput_user_dev user_dev;
  memset(&user_dev, 0, sizeof(struct uinput_user_dev));
  snprintf(user_dev.name, sizeof(user_dev.name), "%s", os_name.c_str());
  for(const auto& abs : _abs)
  {
    if(abs.code >= ABS_CNT) throw std::runtime_error("Invalid ABS axis code: " + std::to_string(abs.code));
    user_dev.absmax[abs.code]=abs.absinfo.maximum;
    user_dev.absmin[abs.code]=abs.absinfo.minimum;
    user_dev.absflat[abs.code]=abs.absinfo.flat;
    user_dev.absfuzz[abs.code]=abs.absinfo.fuzz;
  }

  int bustype = _bustype.value_or(BUS_USB);
  if(!(bustype== BUS_USB || bustype==BUS_BLUETOOTH || bustype==BUS_VIRTUAL)) throw std::runtime_error("Invalid bustype: " + std::to_string(bustype));
  user_dev.id.bustype = bustype;
  user_dev.id.vendor = vendorid;
  user_dev.id.product = productid;
  user_dev.id.version = _version.value_or(1);

  //Setup buttons for device
  for(const auto& key : _keys)
  {
    fd.enable_event(EV_KEY, key);
    available_keys.push_back(key);
  }//for

  //Setup abs axes for device
  for(const auto& abs : _abs)
  {
    fd.enable_event(EV_ABS, abs.code);
    available_abs.push_back(abs.code);
    abs_data[abs.code] = abs.absinfo;
  }//for

  //Setup rel axes for device
  for(const auto& rel : _rel)
  {
    fd.enable_event(EV_REL, rel);
    available_rels.push_back(rel);
  }//for

  fd.create(user_dev);
}

void VirtualDevice::send_key_event(InputCodes::Code code, KeyValue value)
{
  if(code >= key_data.size()) return;
  std::lock_guard<std::mutex> lock(m_mtx);
  key_data[code] = value;
  fd.try_emit(EV_KEY, code,value);
  fd.try_syn();
}

void VirtualDevice::send_abs_event(InputCodes::Code code, AxisValue value)
{
  if(code >= abs_data.size()) return;
  std::lock_guard<std::mutex> lock(m_mtx);
  abs_data[code].value = value;
  fd.try_emit(EV_ABS, code, value);
  fd.try_syn();
}

void VirtualDevice::send_rel_event(InputCodes::Code code, AxisValue value)
{
  if(code >= rel_data.size()) return;
  std::lock_guard<std::mutex> lock(m_mtx);
  rel_data[code] = value;
  fd.try_emit(EV_REL, code, value);
  fd.try_syn();
}

VirtualDevice::KeyValue VirtualDevice::get_key_status(InputCodes::Code t)
{ 
  if(t >= key_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return key_data[t];
}

VirtualDevice::AxisValue VirtualDevice::get_abs_status(InputCodes::Code t)
{ 
  if(t >= abs_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return abs_data[t].value;
}

VirtualDevice::AxisValue VirtualDevice::get_rel_status(InputCodes::Code t)
{
  if(t >= rel_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return rel_data[t];
}

input_absinfo VirtualDevice::get_abs_info(int _i)
{
  if(_i >= abs_data.size()) return {};
  std::lock_guard<std::mutex> lock(m_mtx);
  return abs_data[_i];
}


const std::vector<InputCodes::Code>& VirtualDevice::get_device_key_codes() const
{
  return available_keys;
}

const std::vector<InputCodes::Code>& VirtualDevice::get_device_abs_codes() const
{
  return available_abs;
}

const std::vector<InputCodes::Code>& VirtualDevice::get_device_rel_codes() const
{
  return available_rels;
}




void VirtualDevice::print_verbose_info() const
{
  auto safe_code_name = [&](const InputCodes& ic, unsigned int type, unsigned int code) noexcept -> std::string_view
  {
    try{ return ic.code_name(type, code); }
    catch (...){ return "<unknown>"; }
  };

  auto print_rule = [&](char ch = '-', std::size_t width = 96)
  {
    std::println("{}", std::string(width, ch));
  };

  // Header / Device identity
  print_rule('=');
  std::println("Device : {}", os_name);
  std::println("ID     : {:04x}:{:04x}  (vendor:product)", vendorid, productid);
  std::println("Counts : {} keys | {} abs axes | {} rel axes", available_keys.size(), available_abs.size(), available_rels.size());
  print_rule('=');
  const auto& ic = InputCodes::instance();

  // Keys (multi-column grid)
  if (!available_keys.empty())
  {
      constexpr std::size_t cols = 3;
      std::println("\nKeys ({})", available_keys.size());
      std::println("{:>4}   {:<24}", "Code", "Name");
      print_rule('-', 96);

      for (std::size_t i = 0; i < available_keys.size(); i += cols)
      {
          for (std::size_t c = 0; c < cols; ++c)
          {
              if (i + c >= available_keys.size())
                  break;

              const auto code = available_keys[i + c];
              const auto name = safe_code_name(ic, EV_KEY, code);
              std::print("{:>4} : {:<22}{}", code, name, (c + 1 < cols) ? "  " : "");
          }
          std::println("");
      }
  }

  // Absolute axes
  if (!available_abs.empty())
  {
      std::println("\nAbsolute Axes ({})", available_abs.size());
      std::println("{:>4}  {:<24}  {:>8}  {:>8}  {:>6}  {:>6}  {:>6}",
                   "Code", "Name", "Min", "Max", "Res", "Fuzz", "Flat");
      print_rule('-', 76);

      for (const auto& abs : available_abs)
      {
          const auto name = safe_code_name(ic, EV_ABS, abs);
          const input_absinfo& absinfo = abs_data[abs];
          std::println("{:>4}  {:<24}  {:>8}  {:>8}  {:>6}  {:>6}  {:>6}",
                       abs, name,
                       absinfo.minimum, absinfo.maximum,
                       absinfo.resolution, absinfo.fuzz, absinfo.flat);
      }
  }

  // Relative axes
  if (!available_rels.empty())
  {
      std::println("\nRelative Axes ({})", available_rels.size());
      std::println("{:>4}  {:<24}", "Code", "Name");
      print_rule('-', 32);

      for (const auto code : available_rels)
      {
          const auto name = safe_code_name(ic, EV_REL, code);
          std::println("{:>4}  {:<24}", code, name);
      }
  }

  std::println("");
}
