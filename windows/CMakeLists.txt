# The native test build reuses the analyzer and indexed editor without an
# external plug-in SDK. It is an executable, not a DLL for a DAW.
add_executable(BeatVernier-win WIN32 Main.cpp Capture.h Diagnostics.h)
target_include_directories(BeatVernier-win PRIVATE ..)
target_compile_features(BeatVernier-win PRIVATE cxx_std_20)
target_compile_definitions(BeatVernier-win PRIVATE UNICODE _UNICODE NOMINMAX APP_API
  BV_PIXEL BV_VERSION="${PROJECT_VERSION}")
target_link_libraries(BeatVernier-win PRIVATE ole32 ksuser uuid gdi32 shell32)
set_target_properties(BeatVernier-win PROPERTIES OUTPUT_NAME BeatVernier
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")
if(MINGW)
  target_compile_options(BeatVernier-win PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)
  target_link_options(BeatVernier-win PRIVATE -static -municode -Wl,--gc-sections $<$<CONFIG:MinSizeRel>:-s>)
elseif(MSVC)
  set_property(TARGET BeatVernier-win PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  target_compile_options(BeatVernier-win PRIVATE /utf-8)
endif()
if(BUILD_TESTING)
  add_test(NAME windows_selftest COMMAND BeatVernier-win --self-test)
endif()
