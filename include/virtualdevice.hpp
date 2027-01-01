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

#ifndef CVIRTUAL_JOY_H
#define CVIRTUAL_JOY_H

#include <cstdint>
#include <linux/input.h>
#include <string>
#include <vector>
#include <array>
#include <mutex>
#include <atomic>
#include "uinputfd.hpp"
#include "inputcodes.hpp"

// TODO: Class is under reconstruction (bug fixing etc)
class VirtualDevice
{
public:
  using DeviceId = uint16_t;
  using KeyValue = int8_t;
  using AxisValue = int32_t;

  struct ABSData
  {
    InputCodes::Code code;
    input_absinfo absinfo;
  };

private:
  inline static std::atomic<DeviceId> static_deviceid{0};

  UInputFd fd;

  std::string name;
  std::string os_name;
  DeviceId vendorid;
  DeviceId productid;

  std::vector<InputCodes::Code> available_keys;
  std::vector<InputCodes::Code> available_abs;
  std::vector<InputCodes::Code> available_rels;

  std::array<InputCodes::Code, KEY_CNT> key_data{};
  std::array<input_absinfo, ABS_CNT> abs_data{};
  std::array<InputCodes::Code, REL_CNT> rel_data{};

  std::mutex m_mtx;

public:

  const std::string& get_name() const { return name;}
  const std::string& get_os_name() const { return os_name;}
  KeyValue get_key_status(InputCodes::Code t);
  AxisValue get_abs_status(InputCodes::Code t);
  AxisValue get_rel_status(InputCodes::Code t);
  size_t get_num_key() { return available_keys.size();}
  size_t get_num_abs() { return available_abs.size();}
  size_t get_num_rel() { return available_rels.size();}

  const std::vector<InputCodes::Code>& get_device_key_codes() const;
  const std::vector<InputCodes::Code>& get_device_abs_codes() const;
  const std::vector<InputCodes::Code>& get_device_rel_codes() const;

  input_absinfo get_abs_info(int);

  void send_key_event(InputCodes::Code, KeyValue);
  void send_abs_event(InputCodes::Code, AxisValue);
  void send_rel_event(InputCodes::Code, AxisValue);
  void print_verbose_info() const;

  VirtualDevice(
      const std::string& _name, 
      const std::string& _description, 
      const std::vector<InputCodes::Code>& _keys, 
      const std::vector<ABSData>& _abs, 
      const std::vector<InputCodes::Code>& _rels,
      const std::optional<DeviceId>& _vendorid = std::nullopt, 
      const std::optional<DeviceId>& _productid = std::nullopt,
      const std::optional<uint32_t>& _version = std::nullopt, 
      const std::optional<int>& bustype = std::nullopt
  );

};

#endif
