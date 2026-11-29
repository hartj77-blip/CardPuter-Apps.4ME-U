# Ragnar (README.md): the Bjorn-family autonomous network recon tool, run
# headless as a background service with its web dashboard on port 8000. The
# ZeroShell module is a control panel (on/off, open the dashboard, who may
# reach it) and a live mirror of its e-paper screen on the LCD; the service
# and web UI do the work.
include(${CMAKE_CURRENT_LIST_DIR}/../kit/eink_view.cmake)
zs_app(ragnar "Ragnar" ZS_ICON_TOWER 0x6b4fa0 make_ragnar_app ORDER 230
       SOURCES ragnar.cpp LIBS zs_eink_view)
