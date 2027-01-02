-- ============================================================================
-- Example: Joystick -> virtual mouse
--
-- Maps a HOTAS joystick to a virtual mouse. The trigger (BTN_TRIGGER) toggles
-- between two modes:
--   absolute (default): stick position is mirrored directly onto the cursor
--   relative:           moving the stick away from center nudges the cursor
-- The three mapped buttons pass through as left / right / middle clicks.
-- ============================================================================

-- Virtual-mouse buttons we expose; also used to release them on disconnect.
local MOUSE_BUTTONS = { BTN_LEFT, BTN_RIGHT, BTN_SIDE }

-- Physical devices.
devices = {
  warthog_joystick = {
    path = "/dev/input/by-id/usb-Thustmaster_Joystick_-_HOTAS_Warthog-event-joystick",
  },
}

-- Virtual mouse with both absolute and relative
-- If this does not work, you can create two different devices, one with
-- relative axes, and the other with absolute axes.
virtualdevices = {
  vmouse = {
    osname = "WeJoy Virtual Mouse",
    keys   = MOUSE_BUTTONS,
    abs    = { { code = ABS_X }, { code = ABS_Y } },
    rels   = { REL_X, REL_Y },
  },
}

-- Joystick button -> virtual mouse button.
local BUTTON_MAP = {
  [BTN_TRIGGER] = BTN_LEFT,
  [BTN_THUMB]   = BTN_RIGHT,
  [BTN_THUMB2]  = BTN_SIDE,
}

local AXIS_CODES = { [ABS_X] = true, [ABS_Y] = true }
local SCALE = 6                              -- pixels per step in relative mode
local center  = { [ABS_X] = 0, [ABS_Y] = 0 } -- stick neutral position
local prev    = { [ABS_X] = 0, [ABS_Y] = 0 } -- last stick position
local relative_mode = false

-- Send one step of cursor movement while the stick moves away from center.
local function send_relative(code, value)
  local rel_axis = (code == ABS_X) and REL_X or REL_Y
  local offset     = value - center[code]
  local prev_delta = math.abs(prev[code] - center[code])

  if math.abs(offset) > prev_delta then
    local step = (offset > 0) and 1 or -1
    virtualdevices.vmouse.send_rel_event(rel_axis, step * SCALE)
  end
  prev[code] = value
end

-- Mirror stick position directly onto the cursor (center = no movement).
local function send_absolute(code, value)
  -- remember to normalize with math.floor or math.ceil if the number is fractionilized, otherwise the event will be silently ignored.
  virtualdevices.vmouse.send_abs_event(code, math.floor(value - center[code]))
end

local function release_all_buttons()
  for _, button in ipairs(MOUSE_BUTTONS) do
    virtualdevices.vmouse.send_key_event(button, 0)
  end
end

function devices.warthog_joystick.event(type, code, value)
  if type == EV_KEY then
    if value == 2 then return end -- ignore auto repeats of held buttons for devices that spams them
    local target = BUTTON_MAP[code]
    if not target then return end

    virtualdevices.vmouse.send_key_event(target, value)
    if target == BTN_LEFT and value == 1 then
      relative_mode = not relative_mode
    end

  elseif type == EV_ABS and AXIS_CODES[code] then
    if relative_mode then
      send_relative(code, value)
    else
      send_absolute(code, value)
    end
  end
end

function devices.warthog_joystick.connected()
  local dev = devices.warthog_joystick
  for code in pairs(AXIS_CODES) do
    -- Neutral = midpoint of the axis range; also reset prev so the first
    -- event doesn't jump.
    center[code] = (dev.get_abs_min(code) + dev.get_abs_max(code)) * 0.5
    prev[code]   = center[code]
  end
end

function devices.warthog_joystick.disconnected()
  release_all_buttons()
end
