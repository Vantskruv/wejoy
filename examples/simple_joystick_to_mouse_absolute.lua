-- ============================================================================
-- Example: Joystick -> virtual mouse
--
-- Maps a HOTAS joystick to a virtual mouse.
-- Stick position is mirrored directly onto the cursor
-- The two mapped buttons pass through as left and right clicks.
-- ============================================================================


-- Physical devices.
devices = {
  warthog_joystick = {
    path = "/dev/input/by-id/usb-Thustmaster_Joystick_-_HOTAS_Warthog-event-joystick",
  },
}

-- Virtual mouse.
virtualdevices = {
  vmouse = {
    osname = "WeJoy Virtual Absolute Mouse",
    keys   = { BTN_LEFT, BTN_RIGHT},
    abs    = { { code = ABS_X }, { code = ABS_Y } },
  },
}

-- Stick neutral position
local center_x = 0
local center_y = 0

function devices.warthog_joystick.event(type, code, value)
  if type == EV_KEY then
    if value == 2 then return end -- ignore auto repeats of held buttons for devices that spams them
    if code == BTN_TRIGGER then
      virtualdevices.vmouse.send_key_event(BTN_LEFT, value)
    elseif code == BTN_THUMB then
      virtualdevices.vmouse.send_key_event(BTN_RIGHT, value)
    end
  elseif type == EV_ABS then
    if code == ABS_X then
      virtualdevices.vmouse.send_abs_event(ABS_X, value - center_x)
    elseif code == ABS_Y then
      virtualdevices.vmouse.send_abs_event(ABS_Y, value - center_x)
    end
  end
end

function devices.warthog_joystick.connected()
  -- remember to normalize with math.floor or math.ceil if the number is fractionilized, otherwise the event will be silently ignored.
  center_x = math.floor((devices.warthog_joystick.get_abs_min(ABS_X) + devices.warthog_joystick.get_abs_max(ABS_X)) * 0.5)
  center_y = math.floor((devices.warthog_joystick.get_abs_min(ABS_Y) + devices.warthog_joystick.get_abs_max(ABS_Y)) * 0.5)
end

function devices.warthog_joystick.disconnected()
  virtualdevices.vmouse.send_key_event(BTN_LEFT, 0)
  virtualdevices.vmouse.send_key_event(BTN_RIGHT, 0)
end
