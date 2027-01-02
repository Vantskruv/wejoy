-- ============================================================================
-- Example of an Xbox controll in the virtualdevices table.
-- This is guess work from world wide web sources.
-- There may be different productid:s on different XBox controllers, and some
-- are bluetooth ...
-- ============================================================================

virtualdevices = {
  xpad = {
    osname = "Xbox 360 Controller for Windows",
    vendorid = 0x045e,
    productid = 0x028e,
    version = 1,
    bustype = BUS_USB,
    keys = {
      BTN_TRIGGER,   -- A
      BTN_THUMB,     -- B
      BTN_THUMB2,    -- X
      BTN_TOP,       -- Y
      BTN_TOP2,      -- left shoulder
      BTN_PINKIE,    -- right shoulder
      BTN_BASE,      -- left trigger (button form)
      BTN_BASE2,     -- right trigger (button form)
      BTN_BASE3,     -- Back
      BTN_DEAD,      -- Xbox guide
    },
    abs = {
      { code = ABS_X,     min = -32767, max = 32767 },  -- left stick
      { code = ABS_Y,     min = -32767, max = 32767 },  -- left stick
      { code = ABS_RX,    min = -32767, max = 32767 },  -- right stick
      { code = ABS_RY,    min = -32767, max = 32767 },  -- right stick
      { code = ABS_RZ,    min = 0,      max = 1023   },  -- triggers
      { code = ABS_HAT0X, min = -1,     max = 1      },  -- d-pad
      { code = ABS_HAT0Y, min = -1,     max = 1      },  -- d-pad
    },
  },
}
