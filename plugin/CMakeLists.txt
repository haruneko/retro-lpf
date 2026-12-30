if(NOT EXISTS "${VST3_SDK_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "VST3_SDK_DIR に SDK の場所を渡す(tools/fetch-sdk.sh で取得)")
endif()

set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT ON CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)
# ビルド環境にある別の expat を VSTGUI が拾わないよう、同梱のものに固定する
set(CMAKE_DISABLE_FIND_PACKAGE_EXPAT ON)
# 既定は VST のロゴ。使用規定の対象なので自前のものにする
set(SMTG_PACKAGE_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resource/plugin.ico")
# SYSTEM: 自前のコードだけを /W4 /WX にし、SDK のヘッダーの警告は出さない
add_subdirectory("${VST3_SDK_DIR}" vst3sdk SYSTEM)
smtg_enable_vst3_sdk()

# SDK は .cpp をプラグイン側でコンパイルさせるので、自前の警告設定から分ける
add_library(rlpf_single_component STATIC
  "${VST3_SDK_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
target_link_libraries(rlpf_single_component PUBLIC sdk)

# プラグイン本体とテストで同じものを使う
add_library(rlpf_plugin STATIC
  ids.h plugin.h plugin.cpp process_block.h process_block.cpp state.h state.cpp
  gui/editor.h gui/editor.cpp gui/views.h gui/views.cpp gui/value_entry.h gui/value_entry.cpp
  gui/layout_generated.h)
target_include_directories(rlpf_plugin PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rlpf_plugin PUBLIC rlpf_core rlpf_single_component vstgui_support imm32)

smtg_add_vst3plugin(Retro-LPF factory.cpp)
target_link_libraries(Retro-LPF PRIVATE rlpf_plugin)
target_compile_definitions(Retro-LPF PRIVATE RLPF_VERSION="${PROJECT_VERSION}")
smtg_target_add_plugin_resources(Retro-LPF RESOURCES resource/editor.uidesc)

add_library(rlpf_memory_stream STATIC "${VST3_SDK_DIR}/public.sdk/source/common/memorystream.cpp")
target_link_libraries(rlpf_memory_stream PUBLIC sdk_common)

add_library(rlpf_module_loader STATIC
  "${VST3_SDK_DIR}/public.sdk/source/vst/hosting/module_win32.cpp")
target_link_libraries(rlpf_module_loader PUBLIC sdk_hosting)

add_executable(rlpf_plugin_tests
  tests/main.cpp tests/host.h tests/test_plugin.cpp tests/test_gui.cpp
  "${PROJECT_SOURCE_DIR}/core/tests/alloc_counter.h"
  "${PROJECT_SOURCE_DIR}/core/tests/alloc_counter.cpp")
target_link_libraries(rlpf_plugin_tests PRIVATE rlpf_plugin sdk_hosting
  rlpf_memory_stream rlpf_module_loader)
target_include_directories(rlpf_plugin_tests PRIVATE "${PROJECT_SOURCE_DIR}/core/tests")
target_include_directories(rlpf_plugin_tests SYSTEM PRIVATE
  "${PROJECT_SOURCE_DIR}/third_party/doctest")
get_target_property(bundle Retro-LPF SMTG_PLUGIN_PACKAGE_PATH)
target_compile_definitions(rlpf_plugin_tests PRIVATE RLPF_BUNDLE="${bundle}"
  RLPF_VERSION="${PROJECT_VERSION}"
  RLPF_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resource")
# できあがったバンドルも読み込んで試す
add_dependencies(rlpf_plugin_tests Retro-LPF)
add_test(NAME plugin COMMAND rlpf_plugin_tests)

if(MSVC)
  foreach(t rlpf_plugin Retro-LPF rlpf_plugin_tests)
    target_compile_options(${t} PRIVATE /W4 /WX /utf-8)
  endforeach()
endif()
