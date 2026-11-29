#!/usr/bin/env python3
"""ZeroOS entry point for Ragnar.

Runs Ragnar's own headlessRagnar.py unchanged, and also starts Ragnar's Display
renderer. headlessRagnar.py starts no display at all, so nothing redraws
web/screen.png: the dashboard's e-paper panel and the app's "Show on screen"
mirror would only ever show a stale picture. With the renderer running,
screen.png shows this device's live state (its Wi-Fi network, hosts, ports,
status).

In headless mode Ragnar has no panel driver (shared_data.epd_helper is None),
so Display falls back to its no-op helper and only writes screen.png. It never
touches SPI, GPIO, the LCD or the keyboard.
"""
import logging
import os
import runpy
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
# Must be set before init_shared is imported, as headlessRagnar.py does.
os.environ['RAGNAR_HEADLESS'] = '1'
sys.path.insert(0, HERE)

from init_shared import shared_data  # noqa: E402  (after the env guard)
from logger import Logger  # noqa: E402

logger = Logger(name="zeroos_ragnar.py", level=logging.INFO)

# Panel types whose Display path drives its own hardware (an LCD, an LED
# matrix) or, for st7789v2 and st7735s, reads a keyboard or keys. ZeroShell owns
# the screen and keyboard, so the renderer is not started for these. Ragnar's
# default, epd2in13_V4, only renders the image.
_HARDWARE_PANELS = {
    "st7789v2", "st7735s", "gc9a01", "ssd1306", "lcd1602",
    "max7219_4panel", "max7219_8panel",
}


def start_display():
    """Start Ragnar's Display renderer. A failure here never stops the service:
    Ragnar and its dashboard still run, only screen.png stays as it was."""
    try:
        shared_data.load_config()
        panel = shared_data.config.get("epd_type")
        if panel in _HARDWARE_PANELS:
            logger.warning(f"Display type '{panel}' drives hardware; not rendering screen.png. "
                           "Set the display type back to epd2in13_V4 in the dashboard.")
            return
        from display import Display
        shared_data.display_should_exit = False
        display = Display(shared_data)
        shared_data.display_instance = display
        threading.Thread(target=display.run, name="RagnarDisplay", daemon=True).start()
        logger.info("Display renderer started (screen.png only)")
    except Exception as e:
        logger.error(f"Display renderer not started: {e}")


if __name__ == "__main__":
    start_display()
    # headlessRagnar.py imports the same init_shared module, so it shares this
    # shared_data; its exit handler sets display_should_exit, which stops the
    # renderer.
    runpy.run_path(os.path.join(HERE, "headlessRagnar.py"), run_name="__main__")
