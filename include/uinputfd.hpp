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

#include "suinput.h"

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <system_error>

class UInputFd
{
public:
  // Opens /dev/input/uinput; throws on failure.
  UInputFd() : m_fd(suinput_open())
  {
    if(m_fd < 0)
      throw std::system_error(errno, std::generic_category(), "suinput_open");
  }

  // Takes ownership of an already-open fd.
  explicit UInputFd(int fd) : m_fd(fd)
  {
    if(m_fd < 0)
      throw std::invalid_argument("UInput: negative fd");
  }

  // Non-copyable.
  UInputFd(const UInputFd&) = delete;
  UInputFd& operator=(const UInputFd&) = delete;

  // Move-only: moving transfers ownership.
  UInputFd(UInputFd&& other) noexcept : m_fd(other.m_fd) { other.m_fd = -1; }
  UInputFd& operator=(UInputFd&& other) noexcept
  {
    if(this != &other)
    {
      close();
      m_fd = other.m_fd;
      other.m_fd = -1;
    }
    return *this;
  }

  ~UInputFd() { close(); }

  // Destroy the device (if created) and close the fd. Idempotent.
  void close()
  {
    if(m_fd >= 0)
    {
      int fd = m_fd;
      m_fd = -1;              // invalidate first: suinput_destroy may fail,
      suinput_destroy(fd);    // and we must not retry a dead fd.
    }
  }

  // Give up ownership; caller is responsible for the fd.
  int release() { int fd = m_fd; m_fd = -1; return fd; }

  int get_fd() const { return m_fd; }

  void enable_event(uint16_t ev_type, uint16_t ev_code) const
  { check(suinput_enable_event(m_fd, ev_type, ev_code), "enable_event"); }

  void create(const struct uinput_user_dev& user_dev) const
  { check(suinput_create(m_fd, &user_dev), "create"); }

  void write_event(const struct input_event* event_p) const
  { check(suinput_write_event(m_fd, event_p), "write_event"); }

  void emit(uint16_t ev_type, uint16_t ev_code, int32_t ev_value) const
  { check(suinput_emit(m_fd, ev_type, ev_code, ev_value), "emit"); }
  

  void emit_click(uint16_t key_code) const
  { check(suinput_emit_click(m_fd, key_code), "emit_click"); }

  void emit_combo(const uint16_t* key_codes, size_t len) const
  { check(suinput_emit_combo(m_fd, key_codes, len), "emit_combo"); }

  void syn() const { check(suinput_syn(m_fd), "syn"); }



  int try_write(const struct input_event* event_p) const noexcept
  {
    return suinput_write_event(m_fd, event_p);
  }

  int try_emit(uint16_t ev_type, uint16_t ev_code, int32_t ev_value) const noexcept
  {
    return suinput_emit(m_fd, ev_type, ev_code, ev_value);
  }

  int try_emit_click(uint16_t key_code) const noexcept
  {
    return suinput_emit_click(m_fd, key_code);
  }

  int try_emit_combo(const uint16_t* key_codes, size_t len) const noexcept
  {
    return suinput_emit_combo(m_fd, key_codes, len);
  }

  int try_syn() const noexcept
  {
    return suinput_syn(m_fd);
  }


private:
  static void check(int r, const char* op)
  {
    if(r < 0)
      throw std::system_error(errno, std::generic_category(),
                              std::string("suinput_") + op);
  }

  int m_fd;
};

