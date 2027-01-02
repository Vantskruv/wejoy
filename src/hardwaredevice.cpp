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

#include "hardwaredevice.hpp"

#include <libevdev-1.0/libevdev/libevdev.h>
#include <fcntl.h>
#include <iostream>
#include <print>
#include "unistd.h"
#include <cstring>
#include <filesystem>
#include "device_identity.hpp"
#include "inputcodes.hpp"

HardwareDevice::HardwareDevice(const std::string& _device_path)
{
  open_device(_device_path);
}

HardwareDevice::~HardwareDevice()
{
  close_device();
};


bool HardwareDevice::open_device(const std::string& _device_path)
{
  close_device();
  
  std::lock_guard<std::mutex> lock(m_mtx);
  device_path = _device_path;
  vendorid = -1;
  productid = -1;

  fd = open(device_path.c_str(), O_RDONLY | O_NONBLOCK);
  if(fd < 0)
  {
    error = std::strerror(errno);
    return false;
  }

  int rc = libevdev_new_from_fd(fd, &evdev);
  if(rc < 0)
  {
    close(fd);
    error = std::strerror(-rc);
    return false;
  }

  vendorid = libevdev_get_id_vendor(evdev);
  productid = libevdev_get_id_product(evdev);
  os_name = libevdev_get_name(evdev);

  key_codes.clear();
  for(size_t i=KEY_RESERVED; i<KEY_CNT; i++)
  {
    if(libevdev_has_event_code(evdev, EV_KEY, i))
    {
      number_of_keys++;
      key_codes.push_back(i);
    }
  }

  abs_codes.clear();
  for(size_t i=ABS_X; i<ABS_CNT; i++)
  {
    if(libevdev_has_event_code(evdev, EV_ABS, i))
    {
      number_of_abs++;
      abs_codes.push_back(i);
      const input_absinfo* info = libevdev_get_abs_info(evdev, i);
      if(info) abs_data[i] = *info;
    }
  }

  rel_codes.clear();
  for(size_t i=REL_X; i<REL_CNT; i++)
  {
    if(libevdev_has_event_code(evdev, EV_REL, i))
    {
      number_of_rels++;
      rel_codes.push_back(i);
    }
  }

  return true;
}

bool HardwareDevice::is_open()
{
  std::lock_guard<std::mutex> lock(m_mtx);
  return evdev!=nullptr;
}


int HardwareDevice::get_fd()
{ 
  std::lock_guard<std::mutex> lock(m_mtx);
  return fd;
}

void HardwareDevice::close_device()
{
  std::lock_guard<std::mutex> lock(m_mtx);
  if(evdev)
  {
    libevdev_free(evdev);
    evdev = nullptr;
  }

  if(fd >= 0)
  {
    close(fd);
    fd = -1;
  }

  key_data.fill(0);
  //abs_data.fill(0);
  //rel_data.fill(0);
}

HardwareDevice::KeyValue HardwareDevice::get_key_status(int _i)
{
  if(_i >= abs_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return key_data[_i];
}

HardwareDevice::AxisValue HardwareDevice::get_abs_status(int _i)
{
  if(_i >= abs_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return abs_data[_i].value;
}

HardwareDevice::AxisValue HardwareDevice::get_rel_status(int _i)
{
  if(_i >= abs_data.size()) return 0;
  std::lock_guard<std::mutex> lock(m_mtx);
  return rel_data[_i];
}

input_absinfo HardwareDevice::get_abs_info(int _i)
{
  if(_i >= abs_data.size()) return {};
  std::lock_guard<std::mutex> lock(m_mtx);
  return abs_data[_i];
}


HardwareDevice::DeviceReadResult HardwareDevice::read_device(std::vector<input_event>* event_frames)
{
    std::lock_guard<std::mutex> lock(m_mtx);
    event_frames->clear();
    if(!evdev) return DeviceReadResult::Error;

    int flags = LIBEVDEV_READ_FLAG_NORMAL;
    bool saw_syn = false;

    for(;;)
    {
        input_event evt;
        int rc = libevdev_next_event(evdev, flags, &evt);

        if(rc == -EAGAIN)
        {
            if(flags & LIBEVDEV_READ_FLAG_SYNC) break;  // truly drained
            flags |= LIBEVDEV_READ_FLAG_SYNC;           // pending events -> drain them
            continue;
        }
        if(rc == -ENODEV) return DeviceReadResult::Disconnected;
        if(rc < 0) return DeviceReadResult::Error;

        if(evt.type == EV_KEY)      key_data[evt.code]        = (evt.value != 0) ? 1 : 0;
        else if(evt.type == EV_ABS) abs_data[evt.code].value  = evt.value;
        else if(evt.type == EV_REL) rel_data[evt.code]        = evt.value;
        event_frames->push_back(evt);
        if(evt.type == EV_SYN) { saw_syn = true; break; }  // complete frame
        // rc == LIBEVDEV_READ_STATUS_SYNC just means "more fragments" — keep looping
    }

    if(event_frames->empty()) return DeviceReadResult::Empty;
    return saw_syn ? DeviceReadResult::Frame : DeviceReadResult::Partial;
    // Partial: fd drained mid-frame (shouldn't normally happen; log it if you see it)
}

HardwareDevice::DeviceId HardwareDevice::get_vendor_id() const
{
  return vendorid;
}
HardwareDevice::DeviceId HardwareDevice::get_product_id() const
{
  return productid;
}
const std::string& HardwareDevice::get_os_name() const
{
  return os_name;
};
const std::string& HardwareDevice::get_device_path() const
{
  return device_path;
};



size_t HardwareDevice::get_num_key() const
{
  return number_of_keys;
}

size_t HardwareDevice::get_num_abs() const
{
  return number_of_abs;
}

size_t HardwareDevice::get_num_rel() const
{
  return number_of_rels;
}

std::vector<InputCodes::Code> HardwareDevice::get_device_key_codes()
{
  std::lock_guard<std::mutex> lock(m_mtx);
  return key_codes;
}
std::vector<InputCodes::Code> HardwareDevice::get_device_abs_codes()
{
  std::lock_guard<std::mutex> lock(m_mtx);
  return abs_codes;
}
std::vector<InputCodes::Code> HardwareDevice::get_device_rel_codes()
{
  std::lock_guard<std::mutex> lock(m_mtx);
  return rel_codes;
}


void HardwareDevice::print_concise_info()
{
  printf("Name: %s\n", get_os_name().c_str());
  printf("Keys(%zu), Absolute axes(%zu), Relative axes(%zu)\n", get_num_key(), get_num_abs(), get_num_rel());
}

void HardwareDevice::print_verbose_info()
{
  if (evdev == nullptr) return;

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
  std::println("Counts : {} keys | {} abs axes | {} rel axes", key_codes.size(), abs_codes.size(), rel_codes.size());
  print_rule('=');
  const auto& ic = InputCodes::instance();

  // Keys (multi-column grid)
  if (!key_codes.empty())
  {
      constexpr std::size_t cols = 3;
      std::println("\nKeys ({})", key_codes.size());
      std::println("{:>4}   {:<24}", "Code", "Name");
      print_rule('-', 96);

      for (std::size_t i = 0; i < key_codes.size(); i += cols)
      {
          for (std::size_t c = 0; c < cols; ++c)
          {
              if (i + c >= key_codes.size())
                  break;

              const auto code = key_codes[i + c];
              const auto name = safe_code_name(ic, EV_KEY, code);
              std::print("{:>4} : {:<22}{}", code, name, (c + 1 < cols) ? "  " : "");
          }
          std::println("");
      }
  }

  // Absolute axes
  if (!abs_codes.empty())
  {
      std::println("\nAbsolute Axes ({})", abs_codes.size());
      std::println("{:>4}  {:<24}  {:>8}  {:>8}  {:>6}  {:>6}  {:>6}",
                   "Code", "Name", "Min", "Max", "Res", "Fuzz", "Flat");
      print_rule('-', 76);

      for (const auto code : abs_codes)
      {
          const auto name = safe_code_name(ic, EV_ABS, code);
          const input_absinfo* info = libevdev_get_abs_info(evdev, code);

          if (info == nullptr)
          {
              std::println("{:>4}  {:<24}  (no absinfo)", code, name);
              continue;
          }

          std::println("{:>4}  {:<24}  {:>8}  {:>8}  {:>6}  {:>6}  {:>6}",
                       code, name,
                       info->minimum, info->maximum,
                       info->resolution, info->fuzz, info->flat);
      }
  }

  // Relative axes
  if (!rel_codes.empty())
  {
      std::println("\nRelative Axes ({})", rel_codes.size());
      std::println("{:>4}  {:<24}", "Code", "Name");
      print_rule('-', 32);

      for (const auto code : rel_codes)
      {
          const auto name = safe_code_name(ic, EV_REL, code);
          std::println("{:>4}  {:<24}", code, name);
      }
  }

  std::println("");
}


std::vector<std::string> HardwareDevice::SystemDeviceData::get_device_paths()
{
  const std::filesystem::path dir{"/dev/input/"};
  std::vector<std::string> system_device_paths;
  
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator{dir, ec})
  {
    if(entry.path().filename().string().starts_with("event")) system_device_paths.emplace_back(entry.path());
  }

  if(ec) std::cerr << "HardwareDevice::SystemDeviceData::get_device_paths: Error iterating " << dir << ": " << ec.message() << '\n';

  return system_device_paths;
}

void HardwareDevice::SystemDeviceData::print_concise_device_infos()
{
  const std::filesystem::path dir{"/dev/input/"};
  std::vector<std::string> system_device_paths;

  std::error_code ec;
  for(const auto& entry : std::filesystem::directory_iterator{dir, ec})
  {
    system_device_paths.emplace_back(entry.path());
  }

  for(const auto& path : system_device_paths)
  {
    HardwareDevice joy(path);
    if(!joy.is_open()) continue;
    if(joy.get_num_key() == 0 && joy.get_num_abs() == 0 && joy.get_num_rel() == 0) continue;
    joy.print_concise_info();
  }

  if(ec) std::cerr << "HardwareDevice::SystemDeviceData::print_concise_device_infos: Error iterating " << dir << ": " << ec.message() << '\n';
}


std::vector<std::string> HardwareDevice::SystemDeviceData::get_persistant_device_paths()
{
  auto device_paths = HardwareDevice::SystemDeviceData::get_device_paths();

  std::vector<std::string> persistant_device_paths;

  for(const auto& path : device_paths)
  {
    auto di = DeviceIdentity::resolve_persistent_paths(path);
    if(di.is_persistant() && di.is_event()) persistant_device_paths.push_back(di.by_id.value());
  }

  return persistant_device_paths;

}
std::vector<std::unique_ptr<HardwareDevice>> HardwareDevice::SystemDeviceData::get_devices()
{
  auto device_paths = HardwareDevice::SystemDeviceData::get_device_paths();

  std::vector<std::unique_ptr<HardwareDevice>> devices;

  for(const auto& path : device_paths)
  {
    auto di = DeviceIdentity::resolve_persistent_paths(path);
    if(di.is_persistant() && di.is_event())
    {
      auto device = std::make_unique<HardwareDevice>(path);
      if(!device->is_open()) continue;
      devices.emplace_back(std::move(device));
    }
  }

  return devices;
}

