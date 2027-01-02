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

#include <iostream>
#include <linux/input.h>
#include <string>
#include <unistd.h> //sleep
#include <csignal>
#include <print>
#include <wejoy.hpp>


#define WEJOY_VERSION 0.4

enum class Action { Run, Help, ListDevices, ShowDeviceInfo, ListCodes};

struct Options
{
  Action action = Action::Help;
  std::string config_path;
  bool verbose = false;
};

void print_help(const char* prog)
{
  std::cout << "WeJoy v" << WEJOY_VERSION << " by Johannes Bergmark\n\n";
  std::cout << "Usage: " << prog << " <config.lua> [options]\n"
            << "\nOptions:\n"
            << "  -v, --verbose                        Print detailed virtual device info when running\n"
            << "  --list-devices                       List available devices in /dev/input/by-id/\n"
            << "  --show-device-info <event path>      Show info for a specific device\n"
            << "  --list-codes                         Show a list of codes that has names for reference\n"
            << "  -h, --help                           Show this help\n";
}

Options parse_args(int argc, char** argv)
{
  Options o;
  std::vector<std::string> positional;

  for(int i = 1; i < argc; ++i)
  {
    const std::string arg = argv[i];
    if(arg == "-h" || arg == "--help") { o.action = Action::Help; return o; }
    if(arg == "--list-devices") { o.action = Action::ListDevices; return o; }
    if(arg == "-v" || arg == "--verbose") { o.verbose = true; continue; }
    if(arg == "--show-device-info")
    {
      if(i + 1 >= argc) { std::cerr << "--show-device-info requires a device path.\n"; std::exit(1); }
      o.action = Action::ShowDeviceInfo;
      o.config_path = argv[++i];
      return o;
    }
    if(arg == "--list-codes") { o.action = Action::ListCodes; return o; }
    if(!arg.empty() && arg.front() == '-')
    {
      std::cerr << "Unknown option: " << arg << "\n";
      print_help(argv[0]);
      std::exit(1);
    }
    positional.push_back(arg);
  }

  if(positional.size() > 1)
  {
    std::cerr << "Expected at most one config file.\n";
    print_help(argv[0]);
    std::exit(1);
  }
  if(positional.empty()) { o.action = Action::Help; return o; }

  o.action = Action::Run;
  o.config_path = positional[0];
  return o;
}

void list_devices()
{
  const auto devices = HardwareDevice::SystemDeviceData::get_persistant_device_paths();
  std::cout << "Devices found: " << devices.size() << "\n";
  for(const auto& d : devices) std::cout << d << "\n";
}

int main(int argc, char** argv)
{
  const Options opts = parse_args(argc, argv);

  switch(opts.action)
  {
    case Action::Help:        print_help(argv[0]); return 0;
    case Action::ListDevices: list_devices(); return 0;
    case Action::ShowDeviceInfo:
    {
      HardwareDevice hwdev(opts.config_path);
      if(!hwdev.is_open()) { std::cerr << "Failed to open device.\n"; return 1; }
      hwdev.print_verbose_info();
      return 0;
    }
    case Action::ListCodes:
    {
      const InputCodes& ic = InputCodes::instance();
      std::println("==================== Keys/buttons ====================");
      std::println("{:<4}  {:<24}", "Code", "Name");
      for(const auto& code : ic.key_map()) std::println("{:<4}  {:<24}", code.first, code.second);
      std::println("\n==================== Absolute axes ===================");
      std::println("{:<4}  {:<24}", "Code", "Name");
      for(const auto& code : ic.abs_map()) std::println("{:<4}  {:<24}", code.first, code.second);
      std::println("\n==================== Relative axes ===================");
      std::println("{:<4}  {:<24}", "Code", "Name");
      for(const auto& code : ic.rel_map()) std::println("{:<4}  {:<24}", code.first, code.second);
      return 0;
    }
    case Action::Run: break;
  }

  // Print version and my glorious name
  std::cout << "WeJoy v" << WEJOY_VERSION << " by Johannes Bergmark\n";

  sigset_t mask;
  sigemptyset(&mask);
  sigaddset(&mask, SIGINT);
  sigaddset(&mask, SIGTERM);
  sigaddset(&mask, SIGHUP);
  pthread_sigmask(SIG_BLOCK, &mask, nullptr); // block before spawning threads, so they inherit the mask


  std::unique_ptr<WeJoy> wejoy;
  try
  {
    wejoy = std::make_unique<WeJoy>(opts.config_path);
    wejoy->reset_stop();
  }
  catch(const std::runtime_error& e)
  {
    std::cerr << e.what() << "\nWeJoy failed to start because of errors.\n";
    return 1;
  }

  {
    std::cout << "\n==================== List of added hardware devices ====================\n";
    const auto& hwdevs = wejoy->get_hardware_devices();
    for(const auto& hwdev : hwdevs)
    {
      std::cout << hwdev->get_name() << ": " << hwdev->get_os_name() << "\n";
    }
    std::cout << "\n==================== List of added virtual devices =====================\n";
    const auto& vdevs = wejoy->get_virtual_devices();
    for(const auto& vdev : vdevs)
    {
      std::cout << vdev->get_name() << ": " << vdev->get_os_name() << "\n";
    }
    std::cout << std::endl;
  }

  if(opts.verbose)
  {
    for(const auto& vdev : wejoy->get_virtual_devices()) vdev->print_verbose_info();
  }

  std::cout << "Press 'Ctrl C' to quit.\n";
  std::thread wejoy_run([&] { wejoy->run(); });

  int sig;
  if(sigwait(&mask, &sig) != 0) std::cerr << "sigwait failed.\n";
  std::cout << "\nStopping WeJoy ...\n";
  wejoy->stop();
  wejoy_run.join();

  std::cout << "Cleaning up memory ...\n";
  wejoy.reset();

  std::cout << "See you later, goodbye!\n";
  return 0;
}
