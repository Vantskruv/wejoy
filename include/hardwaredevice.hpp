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

#include <cstdint>
#include <linux/input.h>
#include <memory>
#include <string>
#include <vector>
#include <array>
#include <mutex>
#include "inputcodes.hpp"

class HardwareDevice           // Represents a joystick device. Allows data to be sampled from it.
{
  public:
    using DeviceId = uint16_t;
    using KeyValue = int8_t;
    using AxisValue = int32_t;

private:
  int fd{-1};
  struct libevdev* evdev = nullptr;
  uint16_t vendorid;
  uint16_t productid;
  std::string os_name;
  std::string device_path;
  std::string name;

  std::vector<input_event> m_event_frames;

  size_t number_of_keys = 0;
  size_t number_of_abs = 0;
  size_t number_of_rels = 0;
  std::array<KeyValue, KEY_CNT> key_data{};         //  Current values of all keys
  std::array<input_absinfo, ABS_CNT> abs_data{};        //  Current values of all axes
  std::array<AxisValue, REL_CNT> rel_data{};        //  Current values of all relative axes
  //std::array<input_absinfo, ABS_CNT> abs_info{};    //  Stored information about all axes

  std::vector<InputCodes::Code> key_codes{};        // List of key codes this device has
  std::vector<InputCodes::Code> abs_codes{};        // List of abs codes this device has
  std::vector<InputCodes::Code> rel_codes{};        // List of rel codes this device has

  std::string error;

  std::mutex m_mtx;

public:
  enum class DeviceReadResult { Frame, Partial, Empty, Disconnected, Error, };

  ~HardwareDevice();
  HardwareDevice(const std::string& devicePath);

  bool                  is_open();
  int                   get_fd();
  DeviceReadResult      read_device(input_event* event); 
  DeviceReadResult      read_device(std::vector<input_event>* event_frames); 
  bool                  open_device(const std::string& devicePath);
  void                  close_device();
  DeviceId              get_vendor_id() const;
  DeviceId              get_product_id() const;
  const std::string&    get_os_name() const;
  const std::string&    get_device_path() const;
  void                  addListener(void(*)(void*, int, int, int), int, int); //Listener, event and type
  size_t                get_num_key() const;
  size_t                get_num_abs() const;
  size_t                get_num_rel() const;
  KeyValue              get_key_status(int);
  AxisValue             get_abs_status(int);
  AxisValue             get_rel_status(int);
  input_absinfo         get_abs_info(int);

  void                  set_name(const std::string& _name) { name = _name;};
  const std::string&    get_name() { return name;}
  void                  print_concise_info();
  void                  print_verbose_info();

  std::vector<InputCodes::Code> get_device_key_codes();
  std::vector<InputCodes::Code> get_device_abs_codes();
  std::vector<InputCodes::Code> get_device_rel_codes();
  
  struct SystemDeviceData
  {
    public:
      static std::vector<std::string> get_device_paths();
      static std::vector<std::string> get_persistant_device_paths();
      static void print_concise_device_infos();
      static std::vector<std::unique_ptr<HardwareDevice>> get_devices();
  };

};
