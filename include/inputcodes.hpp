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

#include <libevdev/libevdev.h>
#include <unordered_map>
#include <string>
#include <format>

class InputCodes
{
  public:
    using Code = uint16_t;
    using CodeMap = std::unordered_map<Code, std::string>;

    static const InputCodes& instance()
    {
      static const InputCodes s_instance;
      return s_instance;
    }


    InputCodes(const InputCodes&) = delete;
    InputCodes& operator=(const InputCodes&) = delete;

    const std::string& code_name(Code ev_type, Code code) const
    {
      const CodeMap& map = code_map(ev_type);
      auto it = map.find(code);
      if(it  == map.end()) throw std::out_of_range("Unknown code " + std::to_string(code) + " for type " + std::to_string(ev_type));
      return it->second;
    }

    const std::string& type_name(Code ev_type) const
    {
      auto it = m_types.find(ev_type);
      if(it == m_types.end()) throw std::out_of_range("Unknown event type " + std::to_string(ev_type));
      return it->second;
    }

    const CodeMap& key_map() const { return m_keys; };
    const CodeMap& abs_map() const { return m_abs; };
    const CodeMap& rel_map() const { return m_rels; };
    const CodeMap& msc_map() const { return m_msc; };
    const CodeMap& type_map() const { return m_types; };

    const CodeMap& code_map(Code ev_type) const
    {
      switch(ev_type)
      {
        case EV_KEY: return key_map();
        case EV_ABS: return abs_map();
        case EV_REL: return rel_map();
        case EV_MSC: return msc_map();
        default:
          throw std::runtime_error("Event type " + std::to_string(ev_type) + " not implemented.");
      }
    }

  private:
    CodeMap m_keys;
    CodeMap m_abs;
    CodeMap m_rels;
    CodeMap m_msc;
    CodeMap m_types;

    InputCodes()
    {
      for (Code type = 0; type < EV_CNT; ++type)
      {
        if(const char* raw_name = libevdev_event_type_get_name(type); raw_name != nullptr) m_types.emplace(type, raw_name);
      }

      populate_codes(EV_KEY, KEY_CNT, "UNKNOWN_KEY", m_keys);
      populate_codes(EV_ABS, ABS_CNT, "UNKNOWN_ABS", m_abs);
      populate_codes(EV_REL, REL_CNT, "UNKNOWN_REL", m_rels);
      populate_codes(EV_MSC, MSC_CNT, "UNKNOWN_MSC", m_msc);
    }

    static void populate_codes(Code ev_type, Code max_cnt, const char* unknown_prefix, CodeMap& target)
    {
      target.reserve(max_cnt);
      for (InputCodes::Code code = 0; code < max_cnt; ++code)
      {
        const char* raw_name = libevdev_event_code_get_name(ev_type, code);
        if (raw_name != nullptr) target.emplace(code, raw_name);
        //else target.emplace(code, std::format("{}_0x{:x}", unknown_prefix, code));
      }
    }
};
