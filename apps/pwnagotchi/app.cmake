# Pwnagotchi (README.md): the jayofelony/pwnagotchi Wi-Fi handshake hunter, run
# headless with its web face on port 8080. Needs a monitor-mode USB Wi-Fi
# adapter (the built-in radio can't). The ZeroShell module is a control panel
# (on/off, open the dashboard, who may reach it) and a live mirror of its
# e-paper face on the LCD; the service and web UI do the work.
include(${CMAKE_CURRENT_LIST_DIR}/../kit/eink_view.cmake)
zs_app(pwnagotchi "Pwnagotchi" ZS_ICON_CHIP 0x2f8f5b make_pwnagotchi_app ORDER 232
       SOURCES pwnagotchi.cpp LIBS zs_eink_view)
