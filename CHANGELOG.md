# Changelog

## Develop

- Added getters and setters for user argument

## v1.4.0

- `lwbtn_reset`: when `btn` is non-NULL, reset only that button; otherwise reset all buttons of `lwobj` (default instance when `NULL`)
- Stop processing the button when `lwbtn_reset` is called from within any event callback. No further events (keep-alive, on-press, delayed on-click) are sent for that button until a new valid press
- `lwbtn_reset` also clears the keep-alive counter
- Add `lwbtn_is_btn_pressed_at_least` to check if button has been continuously pressed for at least the given time
- Add `lwbtn_is_btn_pressed_between` to check if button has been continuously pressed for a time within the `[min, max]` range
- Pressed time functions remain valid within the on-release callback, to check how long the button was pressed before release
- Set on-press time and keep-alive state before the on-press event is sent, so they are valid within the on-press callback

## v1.3.2

- Guard all optional functions with the conditional compilation depending on the user configuration
- Fix potential infinite while loop for keep alive

## v1.3.1

- Fire the on-press/on-release events as soon as the transition happen. Do not wait next process cycle.

## v1.3.0

- Implement getters and setters for the dynamic features
- Implement the consistent use of `lwbtn_time_t` for all time functions and interfaces

## v1.2.1

- Fix the bug with `LWBTN_CFG_TYPE_VARTYPE` being wrongly named and replaced with `LWBTN_CFG_TIME_VARTYPE`

## v1.2.0

- Add detection of the first button state to be inactive before debouncing can even start
- Add macro `LWBTN_CFG_USE_CLICK` with default value to keep click event enabled (backward compatibility) and an option to disable _click_ events
- Rework library CMake with removed INTERFACE type
- Add `LWBTN_CFG_TYPE_VARTYPE` config type to allow user to select _time_ variable type (typically `uint32_t` or `uint16_t`)
- Add `lwbtn_reset` to manually reset the button state
- Fix the platformio library package description

## v1.1.0

- Add `lwbtn_keepalive_get_period` function
- Add `lwbtn_keepalive_get_count` function to get keepalive count
- Add `lwbtn_click_get_count` function to get consecutive clicks
- Add `lwbtn_keepalive_get_count_for_time` function to calculate number of required keep alive tick
- Improve configuration documentation text
- Add `LWBTN_CFG_CLICK_CONSECUTIVE_KEEP_AFTER_SHORT_PRESS` option to report previous clicks, even if last sequence of _onpress_ and _onrelease_ is too short for valid click event.

## v1.0.0

- Send `CLICK` event if there is an overlap between max time between clicks and new click arrives
- Do not send `CLICK` event if there was previously detected long hold press (hold time exceeded max allowed click time)

## v0.0.2

- Add `LWBTN_CFG_GET_STATE_MODE` to control _get state_ mode
- Add option to check if button is currently active (after debounce period has elapsed)
- Add option to set time/click parameters at run time for each button specifically
- Rename `_RUNTIME` configuration with `_DYNAMIC`
- Change `LWBTC_CFG_TIME_DEBOUNCE` to `LWBTC_CFG_TIME_DEBOUNCE_PRESS` and `LWBTC_CFG_TIME_DEBOUNCE_RUNTIME` to `LWBTC_CFG_TIME_DEBOUNCE_PRESS_DYNAMIC` respectively
- Add option release debounce with `LWBTC_CFG_TIME_DEBOUNCE_RELEASE` and `LWBTC_CFG_TIME_DEBOUNCE_RELEASE_DYNAMIC` options

## v0.0.1

- First commit
