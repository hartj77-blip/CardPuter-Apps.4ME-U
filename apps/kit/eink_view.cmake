# zs_eink_view: mirror a headless app's e-paper PNG onto the LCD (eink_view.cpp).
# Used by Bjorn and Ragnar; defined once however many apps include this.
if(NOT TARGET zs_eink_view)
  include(FetchContent)
  # stb_image, for decoding the served screen.png (same pin as the Browser app).
  FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
    SOURCE_SUBDIR none)
  FetchContent_MakeAvailable(stb)
  # No LVGL here: eink_view only fetches and decodes into RGB565 buffers; the
  # app owns the lv_image (modules get LVGL from the host binary at runtime, so
  # linking the static liblvgl.a into a module fails with PIC relocations).
  add_library(zs_eink_view STATIC ${CMAKE_CURRENT_LIST_DIR}/eink_view.cpp)
  target_include_directories(zs_eink_view PUBLIC ${CMAKE_SOURCE_DIR} PRIVATE ${stb_SOURCE_DIR})
  set_target_properties(zs_eink_view PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()
