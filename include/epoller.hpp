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
#include <sys/epoll.h>
#include <unistd.h>
#include <vector>
#include <stdio.h>
#include <stdexcept>
#include <functional>
#include <iostream>
#include <sys/signalfd.h>

class EPoller
{
  public:
    enum class EWaitResult { Timeout, Interrupted, Ready, Error};

    EWaitResult wait(std::vector<uint32_t>& out, int timeout_ms = TIMEOUT_MS)
    {
      out.clear();
      int n = epoll_wait(ep, events, EVENTS_SIZE, timeout_ms);
      if(n < 0)
      {
        if(errno == EINTR) return EWaitResult::Interrupted;
        perror("epoll_wait");
        return EWaitResult::Error;
      }
      else if(n == 0) return EWaitResult::Timeout;

      for(int e = 0; e<n; ++e)
      {
        if(events[e].events & (EPOLLERR | EPOLLHUP))
        {
          const uint32_t& device_index = events[e].data.u32;
          unset_device(device_index);
          if(m_disconnect_cb) m_disconnect_cb(device_index);
          continue;
        }
        out.push_back(events[e].data.u32);
      }
      return out.size() ? EWaitResult::Ready : EWaitResult::Timeout;
    }

    EWaitResult wait_signal(int signal_fd, signalfd_siginfo& out_info, int timeout_ms = TIMEOUT_MS)
    {
      if (signal_fd < 0) return EWaitResult::Error;

      struct epoll_event ev{};
      int n = epoll_wait(ep, &ev, 1, timeout_ms);
      if (n < 0)
      {
        if (errno == EINTR) return EWaitResult::Interrupted;
        perror("epoll_wait");
        return EWaitResult::Error;
      }
      if (n == 0) return EWaitResult::Timeout;

      if (ev.events & (EPOLLERR | EPOLLHUP))
      {
        return EWaitResult::Error;
      }

      if (!(ev.events & EPOLLIN))
      {
        return EWaitResult::Timeout;
      }

      while (true)
      {
        ssize_t bytes = ::read(signal_fd, &out_info, sizeof(out_info));
        if (bytes == static_cast<ssize_t>(sizeof(out_info)))
        {
          return EWaitResult::Ready;
        }
        if (bytes < 0 && errno == EINTR) continue;
        if (bytes < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
          return EWaitResult::Timeout;
        }
        perror("read(signalfd)");
        return EWaitResult::Error;
      }
    }

    void on_disconnect(std::function<void(uint32_t index)> cb) { m_disconnect_cb = cb; }

    void unset_device(uint32_t device_index)
    {
      epoll_ctl(ep, EPOLL_CTL_DEL, fds[device_index], nullptr);
      fds[device_index] = -1;
    }

    bool set_device(int fd, uint32_t device_index)
    {
      if(fd < 0)
      {
        std::cerr << "ERROR: EPoller::set_device: fd is -1\n";
        return false;
      }

      if(device_index >= static_cast<uint32_t>(fds.size()))
      {
        std::cerr << "ERROR: EPoller::set_device: Invalid device_index: " << device_index << ". Available slots: " << fds.size() << std::endl;
        return false;
      }
      if(fds[device_index] >= 0) unset_device(device_index);
      
      fds[device_index] = fd;

      struct epoll_event ev{};
      ev.events = EPOLLIN;
      ev.data.u32 = device_index;
      if(epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev) < 0)
      {
        fds[device_index] = -1;
        throw std::runtime_error("Failed to add device for epoller");
      }

      return true;
    }

    EPoller(const std::vector<int>& fds_)
    {
      ep = epoll_create1(EPOLL_CLOEXEC);
      if(ep < 0) throw std::runtime_error("Failed to create epoll");
     
      fds.assign(fds_.size(), -1);
      for(size_t i=0; i<fds.size(); ++i)
      {
        if(!set_device(fds_[i], i)) throw std::runtime_error("Failed to set device_index " + std::to_string(i));
      }
    }

    EPoller(const EPoller&) = delete;
    EPoller& operator=(const EPoller&) = delete;
    EPoller(EPoller&&) = delete;
    EPoller& operator=(EPoller&&) = delete;

    ~EPoller()
    {
      if(ep>=0) close(ep);
    }

  private:
    static constexpr int EVENTS_SIZE = 16;
    static constexpr int TIMEOUT_MS = 100;
    int ep;
    struct epoll_event events[EVENTS_SIZE];
    std::vector<int> fds;
    std::function<void(uint32_t)> m_disconnect_cb;
};

