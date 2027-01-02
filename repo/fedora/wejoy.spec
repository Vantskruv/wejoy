Name:           wejoy
Version:        0.4
Release:        1%{?dist}
Summary:        Tool to read physical input devices and map them to virtual devices via Lua.

License:        GPL-3.0-or-later
URL:            https://github.com
Source0:        %{url}/archive/refs/tags/v%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(libevdev)
BuildRequires:  pkgconfig(libudev)
BuildRequires:  pkgconfig(lua)

%description
WeJoy reads input events from physical devices (joysticks, mice, keyboards)
and lets you remap them to virtual devices via Lua scripts.

%prep
%autosetup

%build
%cmake -DCMAKE_BUILD_TYPE=Release
%cmake_build

%install
%cmake_install

%files
%license LICENSE
%doc readme.md examples
%{_bindir}/wejoy
%{_udevrulesdir}/99-wejoy.rules

%changelog
* Sat Jan 02 2027 Johannes Bergmark <johannes.bergmark@gmail.com> - 0.4-1
- Initial package for wejoy 0.4

