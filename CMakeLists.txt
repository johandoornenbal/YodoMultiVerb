cmake_minimum_required(VERSION 3.22)
project(YodoMultiVerb VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest)
include(FetchContent)
set(JUCE_PATH "" CACHE PATH "Optional existing JUCE 8.0.12 checkout")
if(JUCE_PATH)
  add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850 GIT_SHALLOW FALSE)
  FetchContent_MakeAvailable(JUCE)
endif()
juce_add_plugin(YodoMultiVerb
  COMPANY_NAME "Doornenbal Audio"
  BUNDLE_ID "nl.doornenbal.yodomultiverb"
  PLUGIN_MANUFACTURER_CODE Jdau
  PLUGIN_CODE Ymvr
  FORMATS VST3
  PRODUCT_NAME "YodoMultiVerb"
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE VST3_CATEGORIES Fx Reverb)
juce_generate_juce_header(YodoMultiVerb)
target_sources(YodoMultiVerb PRIVATE Source/Plugin.cpp Source/HiLo.cpp Source/DeEss.cpp Source/ButterComp2.cpp)
if(APPLE)
  enable_language(OBJCXX)
  set_target_properties(YodoMultiVerb PROPERTIES OBJCXX_STANDARD 17)
  target_sources(YodoMultiVerb PRIVATE Source/WindowOrder.mm)
endif()
target_compile_definitions(YodoMultiVerb PUBLIC
  # AudioToolbox declares Point and AudioBuffer in the global namespace.
  DONT_SET_USING_JUCE_NAMESPACE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=$<BOOL:${APPLE}>)
target_link_libraries(YodoMultiVerb PRIVATE juce::juce_audio_utils)
if(BUILD_TESTING)
  add_library(ebur128_reference STATIC third_party/libebur128/ebur128.c)
  target_include_directories(ebur128_reference PUBLIC third_party/libebur128 PRIVATE third_party/libebur128/queue)
  if(UNIX)
    target_link_libraries(ebur128_reference PUBLIC m)
  endif()
  add_executable(loudness_tests tests/LoudnessTests.cpp)
  target_include_directories(loudness_tests PRIVATE Source)
  target_link_libraries(loudness_tests PRIVATE ebur128_reference)
  add_test(NAME loudness_match COMMAND loudness_tests)
  add_executable(checks tests/Checks.cpp)
  target_include_directories(checks PRIVATE Source "${CMAKE_BINARY_DIR}/YodoMultiVerb_artefacts/JuceLibraryCode" "${JUCE_MODULES_DIR}")
  target_compile_definitions(checks PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
  target_link_libraries(checks PRIVATE YodoMultiVerb)
  add_test(NAME host COMMAND checks)
endif()
