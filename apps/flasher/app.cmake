# ESP Flasher (README.md): put firmware on an ESP32 board on the USB port with
# esptool, from a .bin file, LauncherHub's catalog or M5Launcher's releases.
zs_app(flasher "ESP Flasher" LV_SYMBOL_CHARGE 0xe7352c make_flasher_app ORDER 340
       SOURCES flasher.cpp esp.cpp ../kit/run.cpp ../kit/ui.cpp)
zs_app_test(flasher_test SOURCES tests/flasher_test.cpp esp.cpp)
