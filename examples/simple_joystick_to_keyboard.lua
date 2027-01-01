-- ============================================================================
-- Example simple: Joystick -> virtual keyboard
-- Joystick buttons to keyboard key presses.
-- ============================================================================

devices = {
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
    },
  },
}

function devices.warthog_joystick.event(type, code, value)
  if type ~= EV_KEY then return end -- not an event for keys/buttons
  if value == 2 then return end -- ignore auto repeats of held buttons for devices that spams them

  if code == BTN_TRIGGER then
    virtualdevices.vkbd.send_key_event(KEY_W, value)
  elseif code == BTN_THUMB then
    virtualdevices.vkbd.send_key_event(KEY_A, value)
  elseif code == BTN_THUMB2 then
    virtualdevices.vkbd.send_key_event(KEY_S, value)
  elseif code == BTN_PINKIE then
    virtualdevices.vkbd.send_key_event(KEY_D, value)
  end
end

function devices.warthog_joystick.disconnected()
  -- release all keys if device is disconnected to avoid sticky keys
  virtualdevices.vkbd.send_key_event(KEY_W, 0)
  virtualdevices.vkbd.send_key_event(KEY_A, 0)
  virtualdevices.vkbd.send_key_event(KEY_S, 0)
  virtualdevices.vkbd.send_key_event(KEY_D, 0)
end
