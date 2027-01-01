# WeJoy

## Overview

WeJoy reads input events from physical devices (joysticks, mice, keyboards, ...) and lets you remap them to virtual devices via Lua.
This file documents how to register devices, react to events, and read or send device state.

It is based on [libsuiinput](https://github.com/tuomasjjrasanen/libsuinput), which has been somewhat modified.

## Compilation

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cd build
cmake --build .
```

## General information

> All input constants (`EV_KEY`, `KEY_A`, `BTN_TRIGGER`, `ABS_X`, `REL_Y`, `BUS_USB`, ...) are predefined; you never need to `#include` or define them yourself.
> Instead of these code constants, you can use numeric or hex values, e.g. `300` or `0x12c`.
> To see which codes a device supports, run wejoy from the terminal with the `--show-device-info` option.
> TIP: If you want all the existing codes (that has names) as a side reference you can save them to a file `./wejoy --list-codes > codes.txt`

### Contents

1. [Registering hardware devices](#1-registering-hardware-devices)
2. [Registering virtual devices](#2-registering-virtual-devices)
3. [Device callbacks](#3-device-callbacks)
   - [3.1 connected()](#31-connected)
   - [3.2 disconnected()](#32-disconnected)
   - [3.3 reconnected()](#33-reconnected)
   - [3.4 event()](#34-event)
4. [Reading from hardware devices](#4-reading-from-hardware-devices)
5. [Writing to virtual devices](#5-writing-to-virtual-devices)
6. [Keyboard and mouse notes](#6-keyboard-and-mouse-notes)

---

## 1. Registering hardware devices

To receive device events, a table needs to be created in the script:

```lua
devices = {
  warthog_joystick = {
    path = "/dev/input/by-id/usb-Thustmaster_Joystick_-_HOTAS_Warthog-event-joystick"
  },
  g502_mouse = {
    path = "/dev/input/by-id/usb-Logitech_G502_HERO_Gaming_Mouse_0F84396C3833-event-mouse"
  },
  ducky_keyboard = {
    path = "/dev/input/by-id/usb-DuckyChannel_International_Co.__Ltd._Ducky_Keyboard-event-kbd"
  }
}
```

**Naming rules:**

- Add only the physical devices you want to use, with any name you prefer.
- Avoid spaces and special characters. Recommended: letters, digits and underscores only. The name is how the functions are attached to the device, e.g. `devices.warthog_joystick.event(...)`.

**Finding device paths:**

- Run wejoy with the `--list-devices` option, or browse `/dev/input/`, `/dev/input/by-id/` and `/dev/input/by-path/`.
- Prefer `/dev/input/by-id/` paths in general.
- If you use two identical devices, prefer `/dev/input/by-path/` for those.
- Do **NOT** use paths in `/dev/input/` directly (`event0`, `event1`, ...) — they may change after every reboot.

---

## 2. Registering virtual devices

To register virtual devices, another table needs to be created in the script:

```lua
virtualdevices = {
  my_vjoy = {
    osname = "WeJoy Virtual Demo Joystick",
    vendorid = 0x045e,
    productid = 0x028e,
    version = 1,
    bustype = BUS_USB,
    keys = {
      BTN_TRIGGER,
      BTN_THUMB,
      BTN_LEFT,
      300,
      KEY_A,
      KEY_LEFT_SHIFT,
    },
    abs = {
      { code = ABS_X, min = -32767, max = 32767, fuzz = 0, flat = 0 },
      { code = ABS_Y, min = -32767, max = 32767, fuzz = 0, flat = 0 },
    },
    rels = {
      REL_X,
      REL_Y,
    },
  },
}
```

> **Note:** The snippet above is only a demo of the available fields — see the example files.

**Naming rules:**

- The same naming rules apply here as for hardware devices.

**Required and optional fields:**

| Field | Description |
| --- | --- |
| `osname` | **Required.** The only required field for a virtual device. This is what the device announces as in the system. |
| `keys`, `abs`, `rels` | The buttons and axes the device has. Of course you want to add some. When adding an `abs` axis, only `code` is required; `min`, `max`, `fuzz`, `flat` are optional. |
| `version`, `bustype` | Optional. Bus identity of the virtual device; `bustype` defaults to `BUS_USB`. `BUS_BLUETOOTH` and `BUS_VIRTUAL` are the other options. |
| `vendorid`, `productid` | Optional. Can be used to mimic e.g. an Xbox controller. If doing so, remember to match its buttons and abs axes. |

An example of mimicking an Xbox controller can be found in one of the example files, it is only the definition, I am not sure if it is 100% correct as I do not have such a device.

---

## 3. Device callbacks

It is not obligatory to define these functions in the script.

### 3.1 connected()

Called when a hardware device is connected to WeJoy. This happens only when WeJoy starts running.

```lua
function devices.warthog_joystick.connected()
  -- ...
end
```

### 3.2 disconnected()

Called when a hardware device is disconnected — physically, by driver failure, or otherwise. Declare it and act upon it, e.g.:

```lua
function devices.warthog_joystick.disconnected()
  -- ...
end
```

Don't forget any virtual devices that depend on the disconnected device: reset their buttons and axes, otherwise a held button stays held forever.

### 3.3 reconnected()

Called when a hardware device is reconnected to WeJoy. This happens only after the device has been disconnected in **a** WeJoy session.

```lua
function devices.warthog_joystick.reconnected()
  -- ...
end
```

### 3.4 event()

Every hardware device receives events here:

```lua
function devices.warthog_joystick.event(type, code, value)
  -- ...
end
```

> **WARNING:** Do not do time-intensive computation in these functions — it would stall event delivery for all other devices.

**Event parameters:**

**`type`** — The event type:

| Type | Meaning |
| --- | --- |
| `EV_KEY` | joystick buttons, keyboard keys or mouse buttons |
| `EV_ABS` | absolute axes |
| `EV_REL` | relative axes (mice normally use relative axes) |

**`code`** — What triggered the event: a key, button, absolute axis or relative axis — e.g. `KEY_A`, `BTN_TRIGGER`, `ABS_X`, `REL_Y`.
Some devices use codes that have no names defined. See [General information](#general-information) above.

**`value`** — For buttons/keys:

| Value | Meaning |
| --- | --- |
| `0` | button released at this moment |
| `1` | button pressed at this moment |
| `2` | button is held (autorepeat event) |

> **Note:** Not all devices announce `2` (button held).

For `EV_ABS` events, `value` is the raw axis position. Raw ranges differ per device (`0..255`, `0..1023`, `0..65535`, ...) — check the ranges with `--show-device-info` and scale before forwarding.

For `EV_REL` events, `value` is the signed movement delta since the last event.

---

## 4. Reading from hardware devices

For hardware devices, there are only functions to read the status of the device. Example:

```lua
btn_trigger_pressed = devices.warthog_joystick.get_key_status(BTN_TRIGGER)
```

If you don't want to keep track of names like `BTN_TRIGGER` and the others, you can simply use these arrays to retrieve the code instead:

```lua
devices.warthog_joystick.keys[1]
devices.warthog_joystick.abs[1]
devices.warthog_joystick.rels[1]
```

Available functions (`code` is which button, axis or relative axis you want to read, i.e. `BTN_A`, `ABS_X`, `KEY_A`, `REL_Y`, etc.):

| Function | Description |
| --- | --- |
| `get_key_status(code)` | last seen button/key state (`0`/`1`/`2`) |
| `get_abs_status(code)` | last seen raw axis position |
| `get_rel_axis_status(code)` | last seen relative movement delta |
| `get_num_key()` | number of buttons/key device have |
| `get_num_abs()` | number of absolute axes device have |
| `get_num_rel()` | number of relative axes device have |
| `get_abs_min(code)` | raw minimum axis value for this device |
| `get_abs_max(code)` | raw maximum axis value for this device |

---

## 5. Writing to virtual devices

Virtual devices do have the same functions as hardware devices, except that they do not have the `connected()`, `disconnected()`, `reconnected()` and `event()` functions. They have extra functions that set the states of their buttons, absolute axes and relative axes:

| Function | Description |
| --- | --- |
| `send_key_event(code, button_state)` | `button_state`: `0` = release, `1` = press |
| `send_abs_event(code, axis_position)` | must be within the axis's declared `min..max` |
| `send_rel_event(code, delta)` | signed movement delta, same units as the physical device |

> **IMPORTANT:** WeJoy currently accepts only integers as values for the `send_*` functions — fractional numbers are silently ignored. If a value might be fractional, normalize it with `math.floor` or `math.ceil` before passing it. This also applies to values that look integral but are floats, e.g. `3.0`.

Remember also to release buttons after pressing them, i.e.:

```lua
function devices.warthog_joystick.event(type, code, value)
  if type == EV_KEY and code == KEY_A and value == 0 then
    virtualdevices.my_vkbd.send_key_event(KEY_A, 0)
  end
end
```

Otherwise you would have a sticky key or button. The same applies when a physical device is unplugged while a key is held — see [disconnected()](#32-disconnected) above i.e:

```lua
function devices.warthog_joystick.disconnected()
  virtualdevices.my_vkbd.send_key_event(KEY_A, 0)
end
```

---

## 6. Keyboard and mouse notes

Reading keyboard and mouse events works exactly the same as reading events from joysticks. The same applies for sending keyboard and mouse events: just create a virtual device and add the required keys, buttons and axes you want to use in your virtual device table. The below instructions are not hard rules, they are guidelines for mitigating problems.

**Creating a virtual keyboard device:**

- Only add keys in the `KEY_` range (letters, numbers, modifiers).
- Do not add `BTN_` codes — `BTN_LEFT`/`RIGHT`/`MIDDLE` make the device classify as a mouse instead of a keyboard.
- Do not add ABS or REL axes — they pull the device toward mouse/gamepad classification.
- One device, one role: if you need keys AND axes, create two devices.

**Creating a virtual mouse device:**

- Add at least one mouse button: `BTN_LEFT` is the most important; `BTN_RIGHT`, `BTN_MIDDLE`, `BTN_SIDE`, `BTN_EXTRA`, `BTN_FORWARD`, `BTN_BACK`, `BTN_TASK` are also accepted.
- Pointer axes — choose ONE mode:
  - `REL_X` + `REL_Y` (relative, deltas): standard mouse behavior, works on all desktops. Values are signed per-event deltas.
  - `ABS_X` + `ABS_Y` (absolute, positioning): works, but the desktop may treat it as a tablet/touchscreen instead of a mouse — semantics (scaling, gestures) can differ between distros.
- Do not mix `KEY_` keyboard codes with `BTN_` mouse codes on the same device: the capability set matches no real hardware and classification becomes unpredictable.

The freedom, though, is yours — read and start playing with the examples.
Test and try — once your inputs comply, happy fly!
