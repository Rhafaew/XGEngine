cmake_minimum_required(VERSION 3.25)
cmake_policy(SET CMP0169 OLD) # ImGui ships source files, but no CMakeLists.txt.
project(NovaEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)
include(FetchContent)

# This is a separate build root. Do not add targets or sources from the legacy
# root CMake project here. SDL_GPU is the editor's initial GPU backend; scene
# rendering is still developed in the upcoming renderer tasks.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(SDL3)

FetchContent_Declare(imgui_docking
  URL https://codeload.github.com/ocornut/imgui/tar.gz/2e759b98ee727c624e7899241f986a4e563c9bbb
  URL_HASH SHA256=0e19b74c58472b59c6d67b7a26778617074d7139e80b34557cccc8246a9454c5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(imgui_docking)
if(NOT imgui_docking_POPULATED)
  FetchContent_Populate(imgui_docking)
endif()

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(nlohmann_json)

add_library(nova_imgui STATIC
  "${imgui_docking_SOURCE_DIR}/imgui.cpp"
  "${imgui_docking_SOURCE_DIR}/imgui_draw.cpp"
  "${imgui_docking_SOURCE_DIR}/imgui_tables.cpp"
  "${imgui_docking_SOURCE_DIR}/imgui_widgets.cpp"
  "${imgui_docking_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
  "${imgui_docking_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp")
target_include_directories(nova_imgui PUBLIC "${imgui_docking_SOURCE_DIR}" "${imgui_docking_SOURCE_DIR}/backends")
target_link_libraries(nova_imgui PUBLIC SDL3::SDL3-static)

add_library(nova_project STATIC src/project/ProjectStore.cpp src/project/AssetCatalog.cpp src/world/WorldDocument.cpp src/world/MaterialLibrary.cpp src/world/ProceduralGenerator.cpp)
target_include_directories(nova_project PUBLIC include)
target_link_libraries(nova_project PUBLIC nlohmann_json::nlohmann_json)

add_executable(nova_editor
  src/app/main.cpp
  src/app/EditorApplication.cpp
  src/editor/ViewportCanvas.cpp
  src/editor/ShaderCompiler.cpp)
target_link_libraries(nova_editor PRIVATE nova_project nova_imgui SDL3::SDL3-static)
if(MINGW)
  # Keep the standalone editor and test tools runnable without LLVM runtime DLLs.
  target_link_options(nova_editor PRIVATE -static)
endif()
if(BUILD_TESTING)
  add_executable(nova_project_tests tests/ProjectStoreTests.cpp)
  target_link_libraries(nova_project_tests PRIVATE nova_project)
  if(MINGW)
    target_link_options(nova_project_tests PRIVATE -static)
  endif()
  add_test(NAME nova_project_empty_roundtrip COMMAND nova_project_tests)
  add_executable(nova_asset_tests tests/AssetCatalogTests.cpp)
  target_link_libraries(nova_asset_tests PRIVATE nova_project)
  if(MINGW)
    target_link_options(nova_asset_tests PRIVATE -static)
  endif()
  add_test(NAME nova_asset_catalog_contract COMMAND nova_asset_tests)
  add_executable(nova_world_tests tests/WorldDocumentTests.cpp)
  target_link_libraries(nova_world_tests PRIVATE nova_project)
  if(MINGW)
    target_link_options(nova_world_tests PRIVATE -static)
  endif()
  add_test(NAME nova_world_document_contract COMMAND nova_world_tests)
  add_executable(nova_material_tests tests/MaterialLibraryTests.cpp)
  target_link_libraries(nova_material_tests PRIVATE nova_project)
  if(MINGW)
    target_link_options(nova_material_tests PRIVATE -static)
  endif()
  add_test(NAME nova_material_lighting_contract COMMAND nova_material_tests)
  add_executable(nova_shader_tests tests/ShaderCompilerTests.cpp src/editor/ShaderCompiler.cpp)
  target_include_directories(nova_shader_tests PRIVATE include)
  target_link_libraries(nova_shader_tests PRIVATE SDL3::SDL3-static)
  if(MINGW)
    target_link_options(nova_shader_tests PRIVATE -static)
  endif()
  add_test(NAME nova_shader_compiler_contract COMMAND nova_shader_tests)
  set_tests_properties(nova_shader_compiler_contract PROPERTIES SKIP_RETURN_CODE 77)
  add_executable(nova_procedural_tests tests/ProceduralGeneratorTests.cpp)
  target_link_libraries(nova_procedural_tests PRIVATE nova_project)
  if(MINGW)
    target_link_options(nova_procedural_tests PRIVATE -static)
  endif()
  add_test(NAME nova_procedural_generation_contract COMMAND nova_procedural_tests)
  set_target_properties(nova_project_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  set_target_properties(nova_asset_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  set_target_properties(nova_world_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  set_target_properties(nova_material_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  set_target_properties(nova_shader_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  set_target_properties(nova_procedural_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

set_target_properties(nova_editor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
