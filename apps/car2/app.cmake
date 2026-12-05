zs_app(car2 "Car v2" ZS_ICON_CAR 0x1565c0 make_car2_app ORDER 91
       SOURCES car2.cpp)

# Reading a phone's player from busctl and bluetoothctl output (no Bluetooth).
zs_app_test(car2_phone_test SOURCES tests/car2_phone_test.cpp)
# Spoken directions: telling them from other speech, and the sound made
# ready for the recognizer (voice/directions.h, no recognizer needed).
zs_app_test(car2_directions_test SOURCES tests/car2_directions_test.cpp)

# Programs car2.pkg packs from the build's bin/. Linux only: they speak to
# /dev/uinput, and load the recognizer's library.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # iPod mode: zeroos-car2-keys presses the buttons its client reports (live/keys.cpp).
  add_executable(zeroos-car2-keys ${CMAKE_CURRENT_LIST_DIR}/live/keys.cpp)
  set_target_properties(zeroos-car2-keys PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  target_compile_options(zeroos-car2-keys PRIVATE -Wall -Wextra)
  # Spoken directions: zeroos-car2-voice listens to the sound and writes
  # down the directions in it (voice/main.cpp). Vosk's library is loaded
  # when it runs, so building needs nothing of it.
  add_executable(zeroos-car2-voice ${CMAKE_CURRENT_LIST_DIR}/voice/main.cpp)
  set_target_properties(zeroos-car2-voice PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  target_compile_options(zeroos-car2-voice PRIVATE -Wall -Wextra)
  target_link_libraries(zeroos-car2-voice PRIVATE ${CMAKE_DL_LIBS})
endif()
