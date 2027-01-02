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
#include <string>
#include <optional>
#include <filesystem>
#include <sys/stat.h>


class DeviceIdentity
{
  public:
    std::string event_path;                 // e.g. /dev/input/event10
    std::optional<std::string> by_path;     // e.g. /dev/input/by-path/pci-...-event-joystick
    std::optional<std::string> by_id;      // e.g. /dev/input/by-id/usb-...-event-joystick
  
    bool is_persistant() const { return by_path.has_value() && by_id.has_value(); }
    bool is_event() const
    { 
      auto const pos = event_path.find_last_of('/');
      return event_path.substr(pos+1).starts_with("event");
    }

    static DeviceIdentity resolve_persistent_paths(const std::string& event_path)
    {
      DeviceIdentity id;
      id.event_path = event_path;
      id.by_path = DeviceIdentity::find_matching_link("/dev/input/by-path", event_path);
      id.by_id   = DeviceIdentity::find_matching_link("/dev/input/by-id", event_path);
      return id;
    }

    void print_paths()
    {
      printf("Event: %s\n", event_path.c_str());
      printf("ByPath: %s\n", by_path ? by_path->c_str() : "");
      printf("ById: %s\n", by_id ? by_id->c_str() : "");
    }

  private:
    static bool same_char_device(const std::filesystem::path& a, const std::filesystem::path& b, std::error_code& ec)
    {
      struct stat sa{}, sb{};
      if (::stat(a.c_str(), &sa) != 0) {
        ec = std::error_code(errno, std::generic_category());
        return false;
      }
      if (::stat(b.c_str(), &sb) != 0) {
        ec = std::error_code(errno, std::generic_category());
        return false;
      }
      ec.clear();
      return S_ISCHR(sa.st_mode) && S_ISCHR(sb.st_mode) && (sa.st_rdev == sb.st_rdev);
    }

    static std::optional<std::string> find_matching_link(const std::filesystem::path& dir, const std::filesystem::path& target_event)
    {
      std::error_code ec;
      std::filesystem::directory_iterator it(dir, ec);
      if (ec) return std::nullopt;

      const std::filesystem::directory_iterator end;
      for (; it != end; it.increment(ec)) {
        if (ec) {
          ec.clear();
          continue;
        }
        const std::filesystem::path& link = it->path();
        if (same_char_device(link, target_event, ec)) {
          return link.string();
        }
      }
      return std::nullopt;
    }

};


