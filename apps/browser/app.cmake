# stb_image (public domain / MIT): decodes the pictures on pages (picture.cpp).
include(FetchContent)
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(stb)
# What needs no screen, on its own, so the app (a module on the device) and the
# tests share it: pictures (picture.cpp), requests (net.cpp: curl), the full
# view's Chromium (full.cpp) and the address box's suggestions (address.cpp).
add_library(browser_picture STATIC ${CMAKE_CURRENT_LIST_DIR}/picture.cpp ${CMAKE_CURRENT_LIST_DIR}/net.cpp
            ${CMAKE_CURRENT_LIST_DIR}/full.cpp ${CMAKE_CURRENT_LIST_DIR}/address.cpp)
target_include_directories(browser_picture PUBLIC ${CMAKE_SOURCE_DIR} PRIVATE ${stb_SOURCE_DIR})
target_compile_options(browser_picture PRIVATE -Wall -Wextra)
set_target_properties(browser_picture PROPERTIES POSITION_INDEPENDENT_CODE ON)

zs_app(browser "Browser" ZS_ICON_GLOBE 0x3584e4 make_browser_app ORDER 65
       SOURCES browser.cpp page.cpp ../kit/text.cpp LIBS browser_picture)

# The page engine: Markdown, HTML, feeds, Reddit, forms, layout, addresses and pictures (no network, no LVGL).
zs_app_test(browser_test SOURCES tests/page_test.cpp page.cpp ../kit/text.cpp)
# Requests against a stand-in web server: tests/net-test.sh runs it (alone it only checks what curl is told).
zs_app_test(browser_net_test SOURCES tests/net_test.cpp page.cpp ../kit/text.cpp)
# The address box: websites it suggests, and its keys for https://, www. and .com.
zs_app_test(browser_address_test SOURCES tests/address_test.cpp)
# The full view against a real Chromium, when this machine has one (skipped when not).
zs_app_test(browser_full_test SOURCES tests/full_test.cpp)
foreach(_t browser_test browser_net_test browser_address_test browser_full_test)
  if(TARGET ${_t})
    target_link_libraries(${_t} PRIVATE browser_picture pthread)
  endif()
endforeach()
