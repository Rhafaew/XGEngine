cmake_minimum_required(VERSION 3.25)
project(FirstEngine VERSION 0.50.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(USE_AUDIO ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO ON CACHE BOOL "" FORCE)
foreach(format OGG MP3 QOA FLAC XM MOD)
    set(SUPPORT_FILEFORMAT_${format} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(raylib SYSTEM
    URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/6.2
    URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)
include(cmake/PhysicsDependency.cmake)

add_library(mini_engine STATIC
    src/engine/DocumentIO.cpp
    src/engine/Performance.cpp
    src/engine/ContentHash.cpp
    src/engine/DistributionBranding.cpp
    src/engine/StartupDiagnostics.cpp
    src/engine/RuntimeContract.cpp
    src/engine/NativeFiles.cpp
    src/engine/SceneResources.cpp
    src/engine/Application.cpp
    src/engine/CharacterController.cpp
    src/engine/PlayerCamera.cpp
    src/engine/GameInterface.cpp
    src/engine/Scene.cpp
    src/engine/AssetLibrary.cpp
    src/engine/ProjectDocument.cpp
    src/engine/SceneDocument.cpp
    src/engine/SceneGraph.cpp src/engine/SceneComponents.cpp src/engine/Prefab.cpp src/engine/SceneMaterials.cpp
    src/engine/SceneRenderer.cpp src/engine/SceneLighting.cpp src/engine/CharacterResource.cpp
    src/engine/HeightField.cpp
    src/engine/SceneTerrain.cpp
    src/engine/EditableTerrainMesh.cpp
    src/engine/TerrainMesh.cpp
    src/engine/SceneEnvironment.cpp
    src/engine/SceneAudio.cpp
    src/engine/SceneBehavior.cpp
    src/engine/SceneCollectibles.cpp
    src/engine/SceneConnections.cpp
    src/engine/SceneWater.cpp
    src/engine/SceneWaterRenderer.cpp
    src/engine/WaterRenderer.cpp
    src/engine/WorldLighting.cpp
    src/engine/StaticGeometry.cpp
    src/engine/CollisionWorld.cpp
    src/engine/PhysicsOptions.cpp
)
target_include_directories(mini_engine PUBLIC src)
target_compile_definitions(mini_engine PUBLIC FIRST_ENGINE_VERSION="${PROJECT_VERSION}")
target_link_libraries(mini_engine PUBLIC raylib PRIVATE Jolt)
if(WIN32)
    target_link_libraries(mini_engine PUBLIC shell32 psapi)
endif()
target_include_directories(mini_engine SYSTEM PRIVATE third_party)
target_include_directories(mini_engine SYSTEM PRIVATE "${raylib_SOURCE_DIR}/src/external")

add_library(sandbox_support STATIC
    src/game/Inventory.cpp
    src/game/InventoryView.cpp
    src/game/SandboxLevel.cpp
    src/game/ExplorerModel.cpp
    src/game/ExplorerAnimator.cpp
    src/game/NeutralIdle.cpp
    src/game/MixamoAnimator.cpp
    src/game/UiTheme.cpp
    src/game/GameMenu.cpp
    src/game/SaveGame.cpp
    src/game/SceneSession.cpp
    src/game/SceneTravel.cpp
    src/game/ProjectProgress.cpp
    src/game/SceneInterface.cpp
    src/game/SceneProgress.cpp
    src/game/CharacterPlayer.cpp
    src/game/SceneGame.cpp
)
target_link_libraries(sandbox_support PUBLIC mini_engine)
target_include_directories(sandbox_support SYSTEM PRIVATE third_party)
include(cmake/EmbedCharacter.cmake)
add_executable(sandbox src/main.cpp src/game/SandboxGame.cpp)
target_link_libraries(sandbox PRIVATE sandbox_support)
set_target_properties(sandbox PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(WIN32)
    # Abre somente a janela do jogo, mantendo main() e seus argumentos para testes.
    set_target_properties(sandbox PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        target_link_options(sandbox PRIVATE /ENTRY:mainCRTStartup)
    elseif(MINGW)
        target_link_options(sandbox PRIVATE -Wl,--entry,mainCRTStartup)
    endif()
endif()

# O executavel pode rodar sem adicionar o compilador ao PATH.
if(MINGW)
    target_link_options(sandbox PRIVATE -static)
endif()

function(project_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
project_warnings(mini_engine)
project_warnings(sandbox_support)
project_warnings(sandbox)

include(CTest)
if(BUILD_TESTING)
    add_executable(performance_tests tests/PerformanceTests.cpp)
    target_link_libraries(performance_tests PRIVATE mini_engine)
    add_executable(performance_resources_tests tests/PerformanceResourcesTests.cpp)
    target_link_libraries(performance_resources_tests PRIVATE mini_engine)
    if(MINGW)
        target_link_options(performance_tests PRIVATE -static)
        target_link_options(performance_resources_tests PRIVATE -static)
    endif()
    project_warnings(performance_tests)
    project_warnings(performance_resources_tests)
    add_test(NAME performance_data COMMAND performance_tests)
    add_test(NAME performance_resources COMMAND performance_resources_tests)
    add_executable(performance_render_tests tests/PerformanceRenderTests.cpp)
    target_link_libraries(performance_render_tests PRIVATE mini_engine)
    if(MINGW)
        target_link_options(performance_render_tests PRIVATE -static)
    endif()
    project_warnings(performance_render_tests)
    add_test(NAME material_comparison COMMAND performance_render_tests --compare-materials)
    add_executable(water_tests tests/WaterTests.cpp)
    target_include_directories(water_tests SYSTEM PRIVATE third_party)
    target_link_libraries(water_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(water_tests PRIVATE -static)
    endif()
    project_warnings(water_tests)
    add_test(NAME editable_water COMMAND water_tests)
    add_executable(terrain_tests tests/TerrainTests.cpp)
    target_include_directories(terrain_tests SYSTEM PRIVATE third_party)
    target_link_libraries(terrain_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(terrain_tests PRIVATE -static)
    endif()
    project_warnings(terrain_tests)
    add_test(NAME editable_terrain COMMAND terrain_tests)
    add_executable(physics_tests tests/PhysicsTests.cpp)
    target_include_directories(physics_tests SYSTEM PRIVATE third_party)
    target_link_libraries(physics_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(physics_tests PRIVATE -static)
    endif()
    project_warnings(physics_tests)
    add_test(NAME rigid_body_physics COMMAND physics_tests)
    add_executable(collision_tests tests/CollisionTests.cpp)
    target_include_directories(collision_tests SYSTEM PRIVATE third_party)
    target_link_libraries(collision_tests PRIVATE mini_engine)
    if(MINGW)
        target_link_options(collision_tests PRIVATE -static)
    endif()
    project_warnings(collision_tests)
    add_test(NAME static_collision COMMAND collision_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/physics-demo/Colisoes.scene.json")
    add_executable(engine_tests tests/EngineTests.cpp)
    target_link_libraries(engine_tests PRIVATE sandbox_support)
    if(MINGW)
        target_link_options(engine_tests PRIVATE -static)
    endif()
    project_warnings(engine_tests)
    add_test(NAME engine_behavior COMMAND engine_tests)
endif()

add_library(editor_tools STATIC src/editor/ResourceMove.cpp src/editor/ResourceRepair.cpp src/editor/ProjectHealth.cpp src/editor/BuildProcess.cpp src/editor/DistributionBuild.cpp src/editor/TransformTools.cpp src/editor/ViewportControls.cpp src/editor/SceneFiles.cpp src/editor/ProjectBrowser.cpp src/editor/ModelPlacement.cpp src/editor/EditorLayout.cpp src/editor/EditorWindow.cpp src/editor/EditorMessages.cpp src/editor/RecentProjects.cpp src/editor/RecoveryStore.cpp src/editor/EditorPersistence.cpp src/editor/ObjectSelection.cpp src/editor/SceneEdits.cpp src/editor/PrefabFiles.cpp)
target_link_libraries(editor_tools PUBLIC mini_engine)
target_include_directories(editor_tools SYSTEM PRIVATE third_party)
project_warnings(editor_tools)
if(BUILD_TESTING)
    add_executable(compatibility_tests tests/CompatibilityTests.cpp)
    target_link_libraries(compatibility_tests PRIVATE sandbox_support editor_tools)
    target_include_directories(compatibility_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(compatibility_tests PRIVATE -static)
    endif()
    project_warnings(compatibility_tests)
    add_test(NAME compatibility_robustness COMMAND compatibility_tests)
endif()


if(BUILD_TESTING AND WIN32)
    add_executable(build_process_fixture tests/BuildProcessFixture.cpp)
    target_link_libraries(build_process_fixture PRIVATE mini_engine)
    target_include_directories(build_process_fixture SYSTEM PRIVATE third_party)
    add_executable(distribution_build_tests tests/DistributionBuildTests.cpp)
    target_link_libraries(distribution_build_tests PRIVATE editor_tools version)
    target_include_directories(distribution_build_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(build_process_fixture PRIVATE -static)
        target_link_options(distribution_build_tests PRIVATE -static)
    endif()
    project_warnings(build_process_fixture)
    project_warnings(distribution_build_tests)
    add_test(NAME distribution_build COMMAND distribution_build_tests $<TARGET_FILE:build_process_fixture> $<TARGET_FILE:game_runtime>)
endif()
include(cmake/EditorDependencies.cmake)
if(BUILD_TESTING AND WIN32)
    add_executable(locomotion_course tests/LocomotionCourse.cpp)
    target_link_libraries(locomotion_course PRIVATE sandbox_support)
    if(MINGW)
        target_link_options(locomotion_course PRIVATE -static)
    endif()
    project_warnings(locomotion_course)
    add_test(NAME locomotion_course COMMAND locomotion_course)
    add_executable(integration_journey tests/IntegrationJourney.cpp)
    target_link_libraries(integration_journey PRIVATE sandbox_support)
    target_include_directories(integration_journey SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(integration_journey PRIVATE -static)
    endif()
    project_warnings(integration_journey)
    find_program(INTEGRATION_POWERSHELL NAMES pwsh powershell REQUIRED)
    add_test(NAME integrated_lifecycle COMMAND "${INTEGRATION_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/IntegrationTests.ps1"
        -Workflow $<TARGET_FILE:editor_workflow_tests> -Journey $<TARGET_FILE:integration_journey>
        -PackageCheck "${CMAKE_CURRENT_SOURCE_DIR}/scripts/Test-GamePackage.ps1")
    set_tests_properties(integrated_lifecycle PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
endif()
add_library(editor_frontend STATIC
    src/editor/EditorApp.cpp
    src/editor/DistributionPanel.cpp
    src/editor/PerformancePanel.cpp
    src/editor/ProjectHealthPanel.cpp
    src/editor/ProjectPanel.cpp
    src/editor/ModelDrag.cpp
    src/editor/CommandSearch.cpp
    src/editor/EditorPanels.cpp
    src/editor/StartScreen.cpp
    src/editor/RecoveryPanel.cpp
    src/editor/ObjectControls.cpp
    src/editor/HierarchyPanel.cpp
    src/editor/ComponentPanel.cpp
    src/editor/PrefabPanel.cpp
    src/editor/MaterialPanel.cpp
    src/editor/LightingPanel.cpp
    src/editor/PhysicsPanel.cpp
    src/editor/TerrainPanel.cpp
    src/editor/EnvironmentPanel.cpp
    src/editor/HudLayoutEditor.cpp
    src/editor/InterfacePanel.cpp
    src/editor/AudioPanel.cpp
    src/editor/CollectiblePanel.cpp
    src/editor/BehaviorPanel.cpp
    src/editor/CharacterPanel.cpp
    src/editor/ResourceRepairPanel.cpp
    src/editor/EditorPlayControls.cpp
    src/editor/EditorSimulation.cpp
)
target_link_libraries(editor_frontend PUBLIC sandbox_support editor_gizmo editor_tools)
target_include_directories(editor_frontend SYSTEM PRIVATE third_party)
project_warnings(editor_frontend)

add_executable(engine_editor src/editor/main.cpp src/editor/NativeFileDialog.cpp)
target_link_libraries(engine_editor PRIVATE editor_frontend)
set_target_properties(engine_editor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(WIN32)
    target_link_libraries(engine_editor PRIVATE comdlg32)
    set_target_properties(engine_editor PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MINGW)
        target_link_options(engine_editor PRIVATE -static -Wl,--entry,mainCRTStartup)
    elseif(MSVC)
        target_link_options(engine_editor PRIVATE /ENTRY:mainCRTStartup)
    endif()
endif()
project_warnings(engine_editor)
if(BUILD_TESTING)
    add_executable(scene_editor_tests tests/SceneEditorTests.cpp)
    target_link_libraries(scene_editor_tests PRIVATE sandbox_support)
    if(MINGW)
        target_link_options(scene_editor_tests PRIVATE -static)
    endif()
    project_warnings(scene_editor_tests)
    add_test(NAME scene_editor_behavior COMMAND scene_editor_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/editor-demo/clareira.blender.json")
endif()

# A scene-only executable, without the editor or the original island.
add_executable(game_runtime src/game/RuntimeMain.cpp)
target_link_libraries(game_runtime PRIVATE sandbox_support)
set_target_properties(game_runtime PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(WIN32)
    set_target_properties(game_runtime PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MINGW)
        target_link_options(game_runtime PRIVATE -static -Wl,--entry,mainCRTStartup)
    elseif(MSVC)
        target_link_options(game_runtime PRIVATE /ENTRY:mainCRTStartup)
    endif()
endif()
project_warnings(game_runtime)
set_property(TARGET game_runtime APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RuntimeManifest.cmake"
    "${jolt_SOURCE_DIR}/LICENSE" "${raylib_SOURCE_DIR}/LICENSE"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/licenses/miniaudio.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/licenses/json-MIT.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/character/README.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio-natural/CREDITS.md")
add_custom_command(TARGET game_runtime POST_BUILD
    COMMAND "${CMAKE_COMMAND}" "-DRUNTIME=$<TARGET_FILE:game_runtime>"
        "-DVERSION=${PROJECT_VERSION}" "-DCONFIGURATION=${CMAKE_BUILD_TYPE}"
        "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DJOLT_LICENSE=${jolt_SOURCE_DIR}/LICENSE"
        "-DRAYLIB_LICENSE=${raylib_SOURCE_DIR}/LICENSE"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RuntimeManifest.cmake")

if(BUILD_TESTING)
    add_executable(project_tests tests/ProjectTests.cpp)
    target_link_libraries(project_tests PRIVATE sandbox_support)
    if(MINGW)
        target_link_options(project_tests PRIVATE -static)
    endif()
    project_warnings(project_tests)
    add_test(NAME project_behavior COMMAND project_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/editor-demo/clareira.blender.json")
endif()

if(BUILD_TESTING)
    add_executable(transform_tests tests/TransformTests.cpp)
    target_link_libraries(transform_tests PRIVATE editor_tools)
    if(MINGW)
        target_link_options(transform_tests PRIVATE -static)
    endif()
    project_warnings(transform_tests)
    add_test(NAME transform_behavior COMMAND transform_tests)
    add_executable(gizmo_interaction_tests tests/GizmoInteractionTests.cpp)
    target_link_libraries(gizmo_interaction_tests PRIVATE editor_tools editor_gizmo)
    if(MINGW)
        target_link_options(gizmo_interaction_tests PRIVATE -static)
    endif()
    project_warnings(gizmo_interaction_tests)
    add_test(NAME gizmo_interaction COMMAND gizmo_interaction_tests)
    add_executable(scene_file_tests tests/SceneFileTests.cpp)
    target_link_libraries(scene_file_tests PRIVATE editor_tools)
    if(MINGW)
        target_link_options(scene_file_tests PRIVATE -static)
    endif()
    project_warnings(scene_file_tests)
    add_test(NAME scene_file_behavior COMMAND scene_file_tests)
    add_executable(editor_workflow_tests tests/EditorWorkflowTests.cpp)
    target_link_libraries(editor_workflow_tests PRIVATE editor_frontend)
    target_include_directories(editor_workflow_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(editor_workflow_tests PRIVATE -static)
    endif()
    project_warnings(editor_workflow_tests)
    add_test(NAME editor_workflow COMMAND editor_workflow_tests)
    add_executable(project_browser_tests tests/ProjectBrowserTests.cpp)
    target_link_libraries(project_browser_tests PRIVATE editor_tools)
    if(MINGW)
        target_link_options(project_browser_tests PRIVATE -static)
    endif()
    project_warnings(project_browser_tests)
    add_test(NAME project_browser COMMAND project_browser_tests)
    add_executable(asset_library_tests tests/AssetLibraryTests.cpp)
    target_link_libraries(asset_library_tests PRIVATE mini_engine)
    target_include_directories(asset_library_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(asset_library_tests PRIVATE -static)
    endif()
    project_warnings(asset_library_tests)
    add_test(NAME asset_library COMMAND asset_library_tests)
    add_executable(editor_ui_tests tests/EditorUiTests.cpp)
    target_link_libraries(editor_ui_tests PRIVATE editor_tools)
    target_include_directories(editor_ui_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(editor_ui_tests PRIVATE -static)
    endif()
    project_warnings(editor_ui_tests)
    add_test(NAME editor_ui COMMAND editor_ui_tests)
    add_executable(recent_projects_tests tests/RecentProjectsTests.cpp)
    target_link_libraries(recent_projects_tests PRIVATE editor_tools)
    target_include_directories(recent_projects_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(recent_projects_tests PRIVATE -static)
    endif()
    project_warnings(recent_projects_tests)
    add_test(NAME recent_projects COMMAND recent_projects_tests)
    add_executable(recovery_tests tests/RecoveryTests.cpp)
    target_link_libraries(recovery_tests PRIVATE editor_tools)
    target_include_directories(recovery_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(recovery_tests PRIVATE -static)
    endif()
    project_warnings(recovery_tests)
    add_test(NAME recovery_behavior COMMAND recovery_tests)
    add_executable(persistence_tests tests/PersistenceTests.cpp)
    target_link_libraries(persistence_tests PRIVATE editor_tools)
    if(MINGW)
        target_link_options(persistence_tests PRIVATE -static)
    endif()
    project_warnings(persistence_tests)
    add_test(NAME editor_persistence COMMAND persistence_tests)
    add_executable(selection_tests tests/SelectionTests.cpp)
    target_link_libraries(selection_tests PRIVATE editor_tools)
    target_include_directories(selection_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(selection_tests PRIVATE -static)
    endif()
    project_warnings(selection_tests)
    add_test(NAME object_selection COMMAND selection_tests)
    add_executable(prefab_tests tests/PrefabTests.cpp)
    target_link_libraries(prefab_tests PRIVATE editor_tools)
    target_include_directories(prefab_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(prefab_tests PRIVATE -static)
    endif()
    project_warnings(prefab_tests)
    add_test(NAME prefab_behavior COMMAND prefab_tests)

    add_executable(component_tests tests/ComponentTests.cpp)
    target_link_libraries(component_tests PRIVATE editor_tools)
    target_include_directories(component_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(component_tests PRIVATE -static)
    endif()
    project_warnings(component_tests)
    add_test(NAME scene_components COMMAND component_tests)

    add_executable(hierarchy_tests tests/HierarchyTests.cpp)
    target_link_libraries(hierarchy_tests PRIVATE editor_tools)
    target_include_directories(hierarchy_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(hierarchy_tests PRIVATE -static)
    endif()
    project_warnings(hierarchy_tests)
    add_test(NAME scene_hierarchy COMMAND hierarchy_tests)
    add_executable(material_tests tests/MaterialTests.cpp)
    target_link_libraries(material_tests PRIVATE editor_tools)
    target_include_directories(material_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(material_tests PRIVATE -static)
    endif()
    project_warnings(material_tests)
    add_test(NAME scene_materials COMMAND material_tests)
    add_executable(material_render_tests tests/MaterialRenderTests.cpp)
    target_link_libraries(material_render_tests PRIVATE mini_engine)
    add_dependencies(material_render_tests game_runtime)
    if(MINGW)
        target_link_options(material_render_tests PRIVATE -static)
    endif()
    project_warnings(material_render_tests)
    add_test(NAME material_rendering COMMAND material_render_tests)
    add_executable(lighting_tests tests/LightingTests.cpp)
    target_link_libraries(lighting_tests PRIVATE editor_tools)
    target_include_directories(lighting_tests SYSTEM PRIVATE third_party)
    add_executable(lighting_render_tests tests/LightingRenderTests.cpp)
    target_link_libraries(lighting_render_tests PRIVATE mini_engine)
    foreach(target lighting_tests lighting_render_tests)
        if(MINGW)
            target_link_options(${target} PRIVATE -static)
        endif()
        project_warnings(${target})
    endforeach()
    add_test(NAME scene_lighting COMMAND lighting_tests)
    add_test(NAME lighting_rendering COMMAND lighting_render_tests)
    add_executable(character_render_tests tests/CharacterRenderTests.cpp)
    target_link_libraries(character_render_tests PRIVATE sandbox_support)
    target_include_directories(character_render_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(character_render_tests PRIVATE -static)
    endif()
    project_warnings(character_render_tests)
    add_test(NAME character_rendering COMMAND character_render_tests)
    add_executable(character_resource_tests tests/CharacterResourceTests.cpp)
    target_link_libraries(character_resource_tests PRIVATE editor_tools)
    target_include_directories(character_resource_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(character_resource_tests PRIVATE -static)
    endif()
    project_warnings(character_resource_tests)
    add_test(NAME character_resources COMMAND character_resource_tests)
    set(bridge_test_python "${CMAKE_CURRENT_SOURCE_DIR}/.tools/llvm-mingw-20261104-ucrt-x86_64/python/bin/python.exe")
    if(EXISTS "${bridge_test_python}")
        add_test(NAME blender_character_bridge COMMAND "${bridge_test_python}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/BlenderCharacterBridgeTests.py")
    endif()
endif()



if(BUILD_TESTING)
    add_executable(audio_tests tests/AudioTests.cpp)
    target_include_directories(audio_tests SYSTEM PRIVATE third_party)
    target_link_libraries(audio_tests PRIVATE sandbox_support editor_tools)
    add_executable(audio_device_tests tests/AudioDeviceTests.cpp)
    target_link_libraries(audio_device_tests PRIVATE mini_engine)
    if(MINGW)
        target_link_options(audio_tests PRIVATE -static)
        target_link_options(audio_device_tests PRIVATE -static)
    endif()
    project_warnings(audio_tests)
    project_warnings(audio_device_tests)
    add_test(NAME scene_audio COMMAND audio_tests)
    add_test(NAME audio_device COMMAND audio_device_tests)
    set_tests_properties(audio_device PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(BUILD_TESTING)
    add_executable(behavior_tests tests/BehaviorTests.cpp)
    add_executable(travel_tests tests/TravelTests.cpp)
    target_link_libraries(travel_tests PRIVATE sandbox_support editor_tools)
    target_include_directories(travel_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(travel_tests PRIVATE -static)
    endif()
    project_warnings(travel_tests)
    add_test(NAME scene_travel COMMAND travel_tests)
    target_link_libraries(behavior_tests PRIVATE sandbox_support editor_tools)
    target_include_directories(behavior_tests SYSTEM PRIVATE third_party)
    if(MINGW)
        target_link_options(behavior_tests PRIVATE -static)
    endif()
    project_warnings(behavior_tests)
    add_test(NAME scene_behaviors COMMAND behavior_tests)
endif()

if(BUILD_TESTING AND WIN32)
    add_executable(editor_window_tests tests/EditorWindowTests.cpp)
    target_link_libraries(editor_window_tests PRIVATE editor_tools user32)
    if(MINGW)
        target_link_options(editor_window_tests PRIVATE -static)
    endif()
    project_warnings(editor_window_tests)
    add_test(NAME editor_window COMMAND editor_window_tests)
    add_executable(native_file_dialog_tests tests/NativeFileDialogTests.cpp)
    target_include_directories(native_file_dialog_tests PRIVATE src)
    target_link_libraries(native_file_dialog_tests PRIVATE comdlg32 user32)
    if(MINGW)
        target_link_options(native_file_dialog_tests PRIVATE -static)
    endif()
    project_warnings(native_file_dialog_tests)
    add_test(NAME native_file_dialog COMMAND native_file_dialog_tests)
    set_tests_properties(native_file_dialog PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
    add_executable(collectible_tests tests/CollectibleTests.cpp)
    target_include_directories(collectible_tests SYSTEM PRIVATE third_party)
    target_link_libraries(collectible_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(collectible_tests PRIVATE -static)
    endif()
    project_warnings(collectible_tests)
    add_test(NAME scene_collectibles COMMAND collectible_tests)
endif()

if(BUILD_TESTING)
    add_executable(progress_tests tests/ProgressTests.cpp)
    target_include_directories(progress_tests SYSTEM PRIVATE third_party)
    target_link_libraries(progress_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(progress_tests PRIVATE -static)
    endif()
    project_warnings(progress_tests)
    add_test(NAME project_progress COMMAND progress_tests)
endif()

if(BUILD_TESTING)
    add_executable(interface_tests tests/InterfaceTests.cpp)
    target_include_directories(interface_tests SYSTEM PRIVATE third_party)
    target_link_libraries(interface_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(interface_tests PRIVATE -static)
    endif()
    project_warnings(interface_tests)
    add_test(NAME game_interface COMMAND interface_tests)
endif()

if(BUILD_TESTING AND WIN32)
    add_executable(consolidation_tests tests/ConsolidationTests.cpp)
    target_include_directories(consolidation_tests SYSTEM PRIVATE third_party)
    target_link_libraries(consolidation_tests PRIVATE sandbox_support editor_tools)
    if(MINGW)
        target_link_options(consolidation_tests PRIVATE -static)
    endif()
    project_warnings(consolidation_tests)
    find_program(ENGINE_POWERSHELL NAMES pwsh powershell REQUIRED)
    add_test(NAME pre_e_consolidation COMMAND "${ENGINE_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/ConsolidationTests.ps1" -Executable $<TARGET_FILE:consolidation_tests>)
    set_tests_properties(pre_e_consolidation PROPERTIES TIMEOUT 120)
    add_test(NAME transactional_publication COMMAND "${ENGINE_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/PublicationTests.ps1")
endif()
