# Custom UI & Boot Splash Guide

This directory contains the on-device UI (`ui.c`, `tuner_ui.c`) as well as the decoupled pixel-crisp RGB565 Custom UI (`ui_home_custom.c`, `ui_home_custom_adapter.c`, `ui_custom_screens.c`, `ui_custom_snapshot.inc`).

## Build Options

Both [firmware/Makefile](../Makefile) and [firmware/harness/Makefile](../harness/Makefile) support two compile-time flags:

| Make Variable | Values | Default | Effect |
| :--- | :--- | :--- | :--- |
| `CUSTOM_HOME` | `1` / `0` | *(unset)* | Enables `-DOPENSTOMP_CUSTOM_HOME` and compiles the custom RGB565 UI screens and splash. |
| `SPLASH` | `aeon` / `openstomp` | `aeon` | When `aeon`, defines `-DAEON_SPLASH` to render the cyberpunk **AEON** boot screen (`ui_render_splash` in `ui_custom_screens.c`). Set `SPLASH=openstomp` to use the original **OPEN STOMP** splash instead. |

> **Note:** Changing `CUSTOM_HOME` or `SPLASH` only changes `CFLAGS`. If you already built in the same directory, force a rebuild (`make -B ...` or `make clean`) so `ui_custom_screens.o` is recompiled.

## Building Firmware

From `firmware/`:

```sh
# Custom UI + AEON boot splash (default)
nix develop --command make CUSTOM_HOME=1

# Custom UI + original OPEN STOMP boot splash
nix develop --command make -B CUSTOM_HOME=1 SPLASH=openstomp

# Stock UI (without Custom UI)
nix develop --command make -B
```

## Desktop Preview (`ui_preview`)

You can render all UI screens (including `00-splash.png`) on the desktop without ARM hardware using `build/ui_preview`:

```sh
# From firmware/
make -B -C harness CUSTOM_HOME=1 SPLASH=aeon build/ui_preview
./harness/build/ui_preview /tmp/ui-preview

# Preview with the original OPEN STOMP splash
make -B -C harness CUSTOM_HOME=1 SPLASH=openstomp build/ui_preview
./harness/build/ui_preview /tmp/ui-preview
```

The rendered PNGs (including `00-splash.png`, `dark-01-perf.png`, etc.) are written to the output directory you pass to `ui_preview`.
