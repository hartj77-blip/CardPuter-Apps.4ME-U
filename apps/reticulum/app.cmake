# Reticulum (README.md): encrypted messages over Reticulum and LXMF, on the
# Cap LoRa-1262, a USB RNode, the local network or an internet hub. The
# daemon is Python (daemon/), packed by reticulum.pkg; core/ is the app's
# client for it and a pretend one for the simulator.
set(RETICULUM_CORE
  ${CMAKE_CURRENT_LIST_DIR}/core/json.cpp ${CMAKE_CURRENT_LIST_DIR}/core/client.cpp
  ${CMAKE_CURRENT_LIST_DIR}/core/fake.cpp)
add_library(reticulum_core STATIC ${RETICULUM_CORE})
target_include_directories(reticulum_core PUBLIC ${CMAKE_SOURCE_DIR})
target_compile_options(reticulum_core PRIVATE -Wall -Wextra)
set_target_properties(reticulum_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
# The socket client's worker thread (not in the browser emulator, which runs
# the pretend daemon on the screen's thread).
if(NOT EMSCRIPTEN)
  find_package(Threads REQUIRED)
  target_link_libraries(reticulum_core PUBLIC Threads::Threads)
endif()

zs_app(reticulum "Reticulum" ZS_ICON_TOWER 0x3d5a98 make_reticulum_app ORDER 141
       SOURCES reticulum.cpp chats.cpp peers.cpp network.cpp ../kit/run.cpp
       LIBS reticulum_core)

# The JSON reader, and the client against the pretend daemon and a socket.
zs_app_test(reticulum_client_test SOURCES tests/client_test.cpp)
if(TARGET reticulum_client_test)
  target_link_libraries(reticulum_client_test PRIVATE reticulum_core)
endif()
