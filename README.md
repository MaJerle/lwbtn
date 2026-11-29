# LwBTN — Lightweight button manager for embedded systems

[![Build & Test](https://github.com/MaJerle/lwbtn/actions/workflows/build-and-test.yml/badge.svg?branch=develop)](https://github.com/MaJerle/lwbtn/actions/workflows/build-and-test.yml)
[![Release](https://img.shields.io/github/v/release/MaJerle/lwbtn)](https://github.com/MaJerle/lwbtn/releases)
[![PlatformIO Registry](https://badges.registry.platformio.org/packages/majerle/library/LwBTN.svg)](https://registry.platformio.org/libraries/majerle/LwBTN)
[![License: MIT](https://img.shields.io/github/license/MaJerle/lwbtn)](LICENSE)
[![Documentation](https://img.shields.io/badge/docs-docs.majerle.eu-blue)](https://docs.majerle.eu/projects/lwbtn/)

LwBTN is a lightweight, platform independent library for button and input-pin management in embedded systems, written in C11.
It debounces raw pin state changes and turns them into press, release, click, multi-click and keep-alive (long-press) events,
delivered through a single application callback. All it needs from the platform is a millisecond time source.

**[📖 Documentation](https://docs.majerle.eu/projects/lwbtn/)** · **[Changelog](CHANGELOG.md)** · **[Releases](https://github.com/MaJerle/lwbtn/releases)**

## Features

- Written in C (C11), compatible with `stdint.h` data types
- Platform independent, requires user to provide millisecond timing source
- No dynamic memory allocation
- Callback-driven event management
- Support for click, multi-click and keep-alive (long press) events
- Pressed-time checks (minimum time or time range), also on release, and multi-button combinations
- Support for software debounce for press and release events
- Runtime configurable debounce, click and keep-alive timing, per button
- Selectable button state acquisition: callback, manual or hybrid mode
- Support for multiple independent button-group instances
- Easy to use and maintain
- User friendly MIT license

## Quick start

```c
#include "lwbtn/lwbtn.h"

/* Buttons to process, with custom argument to identify the pin */
static lwbtn_btn_t btns[] = {
    {.arg = (void*)0},
    {.arg = (void*)1},
};

/* Read the physical state of a button: return 1 when active, 0 otherwise */
static uint8_t
prv_btn_get_state(struct lwbtn* lw, struct lwbtn_btn* btn) {
    (void)lw;
    return gpio_read_pin((uint32_t)(uintptr_t)btn->arg); /* Your GPIO read function */
}

/* Receive button events */
static void
prv_btn_event(struct lwbtn* lw, struct lwbtn_btn* btn, lwbtn_evt_t evt) {
    (void)lw;
    switch (evt) {
        case LWBTN_EVT_ONPRESS:   /* Button pressed (after debounce) */ break;
        case LWBTN_EVT_ONRELEASE: /* Button released */ break;
        case LWBTN_EVT_ONCLICK:   /* Click sequence finished, see lwbtn_click_get_count(btn) */ break;
        case LWBTN_EVT_KEEPALIVE: /* Sent periodically while button is held (long press) */ break;
        default: break;
    }
}

int
main(void) {
    lwbtn_init(btns, sizeof(btns) / sizeof(btns[0]), prv_btn_get_state, prv_btn_event);
    while (1) {
        lwbtn_process(get_tick_ms()); /* Your millisecond time source */
        /* ... */
    }
}
```

A complete example is in [examples/example_win32.c](examples/example_win32.c), and an STM32 project is in [examples/LwBTN-NUCLEO-L011K4](examples/LwBTN-NUCLEO-L011K4).

## Configuration

Timings (debounce, click, keep-alive), enabled events and the state acquisition mode are configured in the `lwbtn_opts.h` file.
Copy [lwbtn/src/include/lwbtn/lwbtn_opts_template.h](lwbtn/src/include/lwbtn/lwbtn_opts_template.h) to your project, rename it to `lwbtn_opts.h`,
and override the defaults listed in [lwbtn_opt.h](lwbtn/src/include/lwbtn/lwbtn_opt.h).
See _Getting started_ in the [documentation](https://docs.majerle.eu/projects/lwbtn/) for details.

## Add to your project

### CMake

```cmake
set(LWBTN_OPTS_FILE ${CMAKE_CURRENT_LIST_DIR}/lwbtn_opts.h) # Optional, default options are used otherwise
add_subdirectory(path/to/lwbtn/lwbtn)
target_link_libraries(${PROJECT_NAME} PRIVATE lwbtn)
```

Optional compiler options and definitions can be set with `LWBTN_COMPILE_OPTIONS` and `LWBTN_COMPILE_DEFINITIONS`, see [lwbtn/library.cmake](lwbtn/library.cmake).

### Any other build system

1. Copy the `lwbtn` folder to your project
2. Add `lwbtn/src/include` to the include path
3. Add the source files from `lwbtn/src/lwbtn/` to the build
4. Create `lwbtn_opts.h` in a folder on the include path (see [Configuration](#configuration))

### PlatformIO

LwBTN is available in the [PlatformIO Registry](https://registry.platformio.org/libraries/majerle/LwBTN). Add it to your `platformio.ini`:

```ini
lib_deps =
    majerle/LwBTN
```

## Contribute

Fresh contributions are always welcome. Simple instructions to proceed:

1. Fork Github repository
2. Follow [C style & coding rules](https://github.com/MaJerle/c-code-style) and use `clang-format` to format the code
3. Create a pull request to `develop` branch with new features or bug fixes

Alternatively you may:

1. Report a bug
2. Ask for a feature request

## License

LwBTN is released under the [MIT license](LICENSE).
