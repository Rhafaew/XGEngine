include(FetchContent)
FetchContent_Declare(editor_imgui
    URL https://codeload.github.com/ocornut/imgui/zip/77fe4588e6af934b4167b91312174ca3fbb0d71a
    URL_HASH SHA256=538d16f785a5a2b181afdd436c94d189710b1eae2db433c14f849af30c4168ff
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(editor_rlimgui
    URL https://codeload.github.com/raylib-extras/rlImGui/zip/5c17e70e98ae9f50ca94bdcad0e3b3536b46a203
    URL_HASH SHA256=77f65f7d37cae853c879f67271bdf6c4dca5675c239958c53c53ad1343e091b9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(editor_imgui editor_rlimgui)
add_library(editor_ui STATIC
    ${editor_imgui_SOURCE_DIR}/imgui.cpp ${editor_imgui_SOURCE_DIR}/imgui_draw.cpp
    ${editor_imgui_SOURCE_DIR}/imgui_tables.cpp ${editor_imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${editor_rlimgui_SOURCE_DIR}/rlImGui.cpp)
target_include_directories(editor_ui SYSTEM PUBLIC ${editor_imgui_SOURCE_DIR} ${editor_rlimgui_SOURCE_DIR})
target_compile_definitions(editor_ui PUBLIC NO_FONT_AWESOME)
target_link_libraries(editor_ui PUBLIC raylib)

# Only the transform widget, pinned and vendored with its MIT license.
add_library(editor_gizmo STATIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imguizmo/ImGuizmo.cpp)
target_include_directories(editor_gizmo SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imguizmo)
target_link_libraries(editor_gizmo PUBLIC editor_ui)
