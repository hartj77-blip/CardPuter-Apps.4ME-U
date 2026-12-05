# DigiCam (README.md): the camera app, ZeroShell's own. Live view, photos,
# movies, playback and the QR reader; jpeg.cpp, avi.cpp and develop.cpp are
# its picture, movie and processing code, tested without a screen below.
zs_app(camera "DigiCam" ZS_ICON_CAMERA 0x8a929c make_camera_app ORDER 80
       SOURCES camera.cpp jpeg.cpp avi.cpp develop.cpp ../kit/run.cpp)
zs_app_test(camera_test SOURCES tests/camera_test.cpp jpeg.cpp avi.cpp develop.cpp)
