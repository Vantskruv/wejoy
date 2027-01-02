-- ============================================================================
-- Example: Joystick -> virtual keyboard
-- Joystick buttons to keyboard key presses with modifier combos, autorepeat-safe.
-- ============================================================================

devices = {
  ducky_keyboard = {
    path = "/dev/input/by-id/usb-DuckyChannel_International_Co.__Ltd._Ducky_Keyboard-event-kbd",
  },
  warthog_joystick = 
  {
    path="/dev/input/by-id/usb-Thustmaster_Joystick_-_HOTAS_Warthog-event-joystick"
  },
}

virtualdevices = {
  vkbd = {
    osname = "WeJoy Virtual Keyboard",
    keys = {
      KEY_W, KEY_A, KEY_S, KEY_D,
      KEY_LEFTSHIFT,
    },
  },
}

-- Physical button -> what the virtual keyboard should send when it is pressed.
-- { code = ..., mods = { ... } } lets one key produce a combo (Shift+W etc.).
local KEY_MAP = {
  [BTN_TRIGGER] = { code = KEY_W, mods = {KEY_LEFTSHIFT}},
  [BTN_THUMB]   = { code = KEY_A },
  [BTN_THUMB2]  = { code = KEY_S },
  [BTN_PINKIE]  = { code = KEY_D },
}

local function release_all()
  for _, entry in pairs(KEY_MAP) do
    for _, mod in ipairs(entry.mods or {}) do
      virtualdevices.vkbd.send_key_event(mod, 0)
    end
    virtualdevices.vkbd.send_key_event(entry.code, 0)
  end
end

function devices.warthog_joystick.event(type, code, value)
  if type ~= EV_KEY then return end

  local entry = KEY_MAP[code]
  if not entry then return end

  if value == 0 then
    -- Released: release mods first, then the key.
    virtualdevices.vkbd.send_key_event(entry.code, 0)
    for _, mod in ipairs(entry.mods or {}) do
      virtualdevices.vkbd.send_key_event(mod, 0)
    end
  elseif value == 1 then
    -- value 1 (press) OR 2 (autorepeat): both just mean "held".
    -- Sending the press again on 2 would spam; we simply ignore repeats
    -- by only acting here — the virtual device already knows it is held.
    for _, mod in ipairs(entry.mods or {}) do
      virtualdevices.vkbd.send_key_event(mod, 1)
    end
    virtualdevices.vkbd.send_key_event(entry.code, 1)
  end
end

function devices.warthog_joystick.connected()
  release_all()
end
function devices.warthog_joystick.disconnected()
  release_all()
end
