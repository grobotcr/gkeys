cmake_minimum_required(VERSION 3.22)
project(GKeysDesktop VERSION 0.12.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "G-KEYS para Windows requiere una compilación x64.")
endif()

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(GKeys
  PRODUCT_NAME "G-KEYS"
  VERSION 0.12.0
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
  ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
  COMPANY_NAME "G-KEYS"
  BUNDLE_ID "app.gkeys.desktop"
  HARDENED_RUNTIME_ENABLED FALSE)

# The same sound bank the iPad app uses.
juce_add_binary_data(GKeysData SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/../App/Resources/GKeys.sf2")

target_sources(GKeys PRIVATE
  Source/Main.cpp
  Source/Model.cpp
  Source/Engine.cpp
  Source/Widgets.cpp
  Source/Dialogs.cpp
  Source/Sources.cpp
  Source/Library.cpp
  Source/LibraryComponent.cpp
  Source/MainComponent.cpp
  Source/AndroidSupport.cpp
  Source/TinySoundFont.cpp)
target_include_directories(GKeys PRIVATE ThirdParty Source)
target_compile_definitions(GKeys PRIVATE
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

if(WIN32)
  target_compile_definitions(GKeys PRIVATE
    JUCE_ASIO=1 JUCE_ASIO_USE_EXTERNAL_SDK=0
    JUCE_WASAPI=1 JUCE_DIRECTSOUND=1 NOMINMAX=1 WIN32_LEAN_AND_MEAN=1)
  if(MSVC)
    target_compile_options(GKeys PRIVATE /utf-8)
  endif()
endif()

target_link_libraries(GKeys PRIVATE GKeysData
  juce::juce_audio_utils juce::juce_gui_extra
  juce::juce_recommended_config_flags)

# Render test: loads SF2, SFZ and sample folders and checks they make sound.
option(GKEYS_TESTS "Build the G-KEYS render test" OFF)
if(GKEYS_TESTS)
  juce_add_console_app(gkeys_render_test PRODUCT_NAME "gkeys_render_test")
  target_sources(gkeys_render_test PRIVATE tests/RenderTest.cpp Source/Sources.cpp Source/Library.cpp
    Source/Model.cpp Source/TinySoundFont.cpp)
  target_include_directories(gkeys_render_test PRIVATE ThirdParty Source)
  target_compile_definitions(gkeys_render_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(gkeys_render_test PRIVATE GKeysData juce::juce_audio_formats juce::juce_events
    juce::juce_recommended_config_flags)
endif()
