-- ============================================================================
-- Example: Joystick -> virtual mouse
--
-- Maps a HOTAS joystick to a virtual mouse.
-- Moving the stick away from center nudges the cursor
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
    osname = "WeJoy Virtual Relative Mouse",
    keys   = {BTN_LEFT, BTN_RIGHT},
    rels   = { REL_X, REL_Y },
  },
}


-- Scale of mouse movement
local SCALE = 6

-- Stick neutral position
local center_x = 0
local center_y = 0

-- last stick position
local prev_x = 0
local prev_y = 0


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
      local offset = value - center_x
      local prev_delta = math.abs(prev_x - center_x)
      if math.abs(offset) > prev_delta then
        local step = (offset > 0) and 1 or -1
        virtualdevices.vmouse.send_rel_event(REL_X, step * SCALE)
      end
      prev_x = value
    elseif code == ABS_Y then
      local offset = value - center_y
      local prev_delta = math.abs(prev_y - center_y)
      if math.abs(offset) > prev_delta then
        local step = (offset > 0) and 1 or -1
        virtualdevices.vmouse.send_rel_event(REL_Y, step * SCALE)
      end
      prev_y = value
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
