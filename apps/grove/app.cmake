# Grove (README.md): things on the Grove port. A NeoPixel LED strip, lit by
# zeroos-grove-ledd through SMI and DMA, and M5Stack's Unit Scroll and Unit
# Dual Button as keys, read by zeroos-grove-inputd. Both are small root services.
zs_app(grove "Grove" LV_SYMBOL_CHARGE 0xd4a017 make_grove_app ORDER 75
       SOURCES grove.cpp ../kit/run.cpp ../kit/ui.cpp)

# The LED strip service, built into the build's bin/; grove.pkg packs it
# from there (tools/build.sh sets ZEROOS_BUILD).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(zeroos-grove-ledd ${CMAKE_CURRENT_LIST_DIR}/ledd/main.cpp
                 ${CMAKE_CURRENT_LIST_DIR}/ledd/smi_ws2812.cpp)
  target_compile_options(zeroos-grove-ledd PRIVATE -Wall -Wextra)
  set_target_properties(zeroos-grove-ledd PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
  add_executable(zeroos-grove-inputd ${CMAKE_CURRENT_LIST_DIR}/inputd/main.cpp)
  target_compile_options(zeroos-grove-inputd PRIVATE -Wall -Wextra)
  set_target_properties(zeroos-grove-inputd PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

# The effects and settings line (no screen), and the service with --dry-run.
zs_app_test(leds_test SOURCES tests/leds_test.cpp)
zs_app_test(controls_test SOURCES tests/controls_test.cpp)
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_test(NAME ledd_test COMMAND ${CMAKE_CURRENT_LIST_DIR}/tests/ledd_check.sh $<TARGET_FILE:zeroos-grove-ledd>)
  add_test(NAME inputd_test COMMAND ${CMAKE_CURRENT_LIST_DIR}/tests/inputd_check.sh $<TARGET_FILE:zeroos-grove-inputd>)
endif()
