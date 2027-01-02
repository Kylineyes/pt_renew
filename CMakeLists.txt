cmake_minimum_required(VERSION 3.24)
project(PtRenew VERSION 0.179.0 LANGUAGES CXX)
option(PT_RENEW_RELEASE_BUILD "构建固定能力范围的 Windows 发行候选" OFF)
option(PT_RENEW_TRACK_CREATION "开放规范简单板的新建、单段与折线放置、端点编辑、换层、分段与框选编辑" ON)
if(PT_RENEW_RELEASE_BUILD)
    set(PT_RENEW_VERSION "${PROJECT_VERSION}-alpha")
    # 只覆盖本次发行配置，不改普通构建的缓存选项。
    set(PT_RENEW_TRACK_CREATION ON)
else()
    set(PT_RENEW_VERSION "${PROJECT_VERSION}-dev")
endif()
configure_file(src/application/Version.h.in generated/application/Version.h @ONLY)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
if(PT_RENEW_RELEASE_BUILD)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_BUILD_TYPE STREQUAL "Release")
        message(FATAL_ERROR "发行构建要求 64 位 MSVC Release。")
    endif()
    file(WRITE "${CMAKE_BINARY_DIR}/generated/release-config.txt"
        "version=${PT_RENEW_VERSION}\nconfiguration=${CMAKE_BUILD_TYPE}\n"
        "qt_version=${Qt6_VERSION}\nqt_dir=${Qt6_DIR}\ntrack_creation=${PT_RENEW_TRACK_CREATION}\n"
        "track_editing_scope=simple-ft-12mil-top-bottom-v1\n"
        "compiler=${CMAKE_CXX_COMPILER_ID}\ncompiler_version=${CMAKE_CXX_COMPILER_VERSION}\n"
        "toolset=$ENV{VCToolsVersion}\nwindows_sdk=$ENV{WindowsSDKVersion}\n")
endif()
include(CTest)

add_library(pt_core STATIC
    src/application/StudioBoard.h
    src/application/StudioBoard.cpp
    src/application/StudioInspection.cpp
    src/application/BoardBorder.h
    src/application/StudioOutline.cpp
    src/io/StudioOutput.cpp
    src/io/OwnedBoardFile.cpp
    src/io/OwnedBoardFile.h
    src/io/StudioPadsRoute.h
    src/io/StudioPadsType.h
    src/io/StudioPadsType.cpp
    src/io/StudioPadsReader.h
    src/io/StudioPadsParts.cpp
    src/io/StudioPadsBoard.cpp
    src/io/StudioPadsBoard.h
    src/io/StudioV3.cpp
    src/io/StudioV3Library.cpp
    src/io/StudioV3.h
    src/io/StudioNetDialect.cpp
    src/io/StudioEdif.cpp
    src/io/StudioEdif.h
    src/io/StudioApertures.h
    src/io/StudioApertures.cpp
    src/io/StudioGerber.cpp
    src/io/StudioCatalog.cpp
    src/io/StudioCatalog.h
    src/io/StudioDxf.cpp
    src/io/StudioOutput.h
    src/application/StudioDefaults.cpp
    src/application/StudioDefaults.h
    src/application/StudioMacros.cpp
    src/application/StudioMacros.h
    src/application/PadProfiles.cpp
    src/application/PadProfiles.h
    src/application/StudioBlock.cpp
    src/application/StudioSelection.cpp
    src/application/StudioPlacement.h
    src/application/StudioPlacement.cpp
    src/application/StudioLibrary.cpp
    src/geometry/PrimitiveHit.h
    src/application/EditHistory.h
    src/application/BoardEditSession.h
    src/application/BoardRecordEdits.cpp
    src/application/BoardRestore.cpp
    src/application/BoardEditSession.cpp
    src/application/TrackPlacementSession.h
    src/application/TrackPlacementSession.cpp
    src/application/TrackPlacementController.h
    src/application/TrackPlacementController.cpp
    src/application/TrackCreationPolicy.h
    src/application/TrackCreationPolicy.cpp
    src/application/CommandCatalog.cpp
    src/application/CommandCatalog.h
    src/application/ComponentTableModel.h
    src/application/ComponentTableModel.cpp
    src/domain/Measurement.h
    src/domain/DocumentInfo.h
    src/domain/PrimitiveId.h
    src/domain/TrackIdentity.h
    src/domain/BoardDocument.h
    src/domain/BoardDocument.cpp
    src/io/LegacyPcbReader.h
    src/io/LegacyPcbLayout.h
    src/io/LegacyPcbReader.cpp
    src/io/LegacyPcbWriter.h
    src/io/LegacyPcbWriter.cpp
    src/io/LegacyFreeTrackCodec.h
    src/io/LegacyFreeTrackCodec.cpp
    src/io/LegacyTrackInsertionPlanner.h
    src/io/LegacyTrackInsertionPlanner.cpp
    src/io/DosText.h
    src/domain/Netlist.h
    src/io/LegacyNetlistReader.h
    src/io/LegacyNetlistReader.cpp
    src/application/NetlistMapping.h
    src/application/NetlistMapping.cpp
    src/domain/FootprintLibrary.h
    src/io/LegacyLibraryReader.h
    src/io/LegacyLibraryReader.cpp
    src/io/LegacyPcbInspector.cpp
    src/io/LegacyPcbInspector.h
)
target_include_directories(pt_core PUBLIC src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(pt_core PUBLIC Qt6::Core)

add_library(pt_geometry STATIC
    src/application/RoutePreviewController.h
    src/application/RoutePreviewController.cpp
    src/application/RouteRuleCheck.h
    src/application/RouteRuleCheck.cpp
    src/application/PadPairController.h
    src/application/PadPairController.cpp
    src/application/BoardAutomation.cpp
    src/application/BoardAutomation.h
    src/application/ComponentMovePreflight.h
    src/application/ComponentMovePreflight.cpp
    src/geometry/BoardGeometry.h
    src/geometry/BoardGeometry.cpp
    src/geometry/EndpointSnapIndex.h
    src/geometry/EndpointSnapIndex.cpp
    src/geometry/StudioDrc.cpp
    src/geometry/StudioDrc.h
    src/geometry/StudioClearance.cpp
    src/geometry/StudioGerberView.cpp
    src/geometry/StudioPostScript.cpp
    src/geometry/StudioGerberView.h
    src/geometry/StudioStringers.cpp
    src/geometry/StudioStack.cpp
    src/geometry/StudioStack.h
    src/geometry/StudioPlane.h
    src/geometry/StudioPlane.cpp
    src/geometry/StudioOptimization.cpp
    src/geometry/StudioReroute.cpp
    src/geometry/StudioRouter.cpp
    src/geometry/StudioRouter.h
    src/geometry/StudioClearance.h
    src/geometry/CopperConnectivity.h
    src/geometry/CopperConnectivity.cpp
)
target_link_libraries(pt_geometry PUBLIC pt_core Qt6::Gui)

add_library(pt_ui STATIC
    src/ui/StudioViewport.h
    src/ui/StudioDialog.h
    src/ui/StudioDialog.cpp
    src/ui/StudioBlockDialog.cpp
    src/ui/StudioProperties.cpp
    src/ui/StudioLayerReview.cpp
    src/ui/StudioDrcDialog.cpp
    src/ui/StudioDrcDialog.h
    src/ui/StudioReport.cpp
    src/ui/StudioDefaultsDialog.cpp
    src/ui/StudioKeyEditor.h
    src/ui/StudioKeyEditor.cpp
    src/ui/StudioMacroDialog.cpp
    src/ui/StudioBackup.cpp
    src/ui/StudioPads.cpp
    src/ui/StudioApertureDialog.cpp
    src/ui/StudioGerberDialog.cpp
    src/ui/StudioGerberBlock.cpp
    src/ui/StudioGerberBlock.h
    src/ui/StudioExportDialog.cpp
    src/ui/StudioPrint.cpp
    src/ui/StudioPrint.h
    src/ui/StudioStackDialog.cpp
    src/ui/StudioPlaneDialog.cpp
    src/ui/StudioHighlightDialog.cpp
    src/ui/StudioRouterDialog.cpp
    src/io/NewFile.h
    src/ui/StudioLibraryDialog.cpp
    src/ui/BoardCanvas.cpp
    src/ui/BoardCanvas.h
    src/ui/BoardCommandDialog.h
    src/ui/BoardRenderer.h
    src/ui/BoardRenderer.cpp
    src/ui/MainWindowPad.cpp
    src/ui/MainWindowPointerMove.cpp
    src/ui/MainWindowColors.cpp
    src/ui/MainWindowKeys.cpp
    src/ui/MainWindowJump.cpp
    src/ui/MainWindowSilk.cpp
    src/ui/MainWindowComponent.cpp
    src/ui/MainWindowNet.cpp
    src/ui/MainWindowBlock.cpp
    src/ui/MainWindow.cpp
    src/ui/MainWindowAutomation.cpp
    src/ui/MainWindow.h
    src/ui/ComponentBrowser.h
    src/ui/ComponentBrowser.cpp
    src/ui/ComponentPreviewDialog.h
    src/ui/ComponentPreviewDialog.cpp
    src/ui/NetlistBrowser.h
    src/ui/NetlistBrowser.cpp
    src/ui/LibraryBrowser.h
    src/ui/LibraryBrowser.cpp
)
target_link_libraries(pt_ui PUBLIC pt_geometry Qt6::Widgets Qt6::Concurrent)

qt_add_executable(pt-renew WIN32 src/main.cpp)
target_link_libraries(pt-renew PRIVATE pt_ui)

add_executable(pt-library-check tools/InspectLibrary.cpp)
set_target_properties(pt-library-check PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-library-check PRIVATE pt_core)

add_executable(pt-netlist-check tools/InspectNetlist.cpp)
set_target_properties(pt-netlist-check PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-netlist-check PRIVATE pt_core)

add_executable(pt-copper-check tools/InspectCopper.cpp)
set_target_properties(pt-copper-check PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-copper-check PRIVATE pt_geometry)

add_executable(pt-pcb-check tools/InspectPcb.cpp)
set_target_properties(pt-pcb-check PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-pcb-check PRIVATE pt_core)

add_executable(pt-net-convert tools/StudioNetConvert.cpp)
set_target_properties(pt-net-convert PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-net-convert PRIVATE pt_core)

add_executable(pt-key-check tools/StudioKeyCheck.cpp)
set_target_properties(pt-key-check PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-key-check PRIVATE pt_core)

add_executable(pt-v3-convert tools/StudioV3Convert.cpp)
set_target_properties(pt-v3-convert PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-v3-convert PRIVATE pt_core)

add_executable(pt-pads-convert tools/StudioPadsConvert.cpp)
set_target_properties(pt-pads-convert PROPERTIES WIN32_EXECUTABLE FALSE)
target_link_libraries(pt-pads-convert PRIVATE pt_core)

foreach(target pt_core pt_geometry pt_ui pt-renew pt-library-check pt-netlist-check pt-copper-check pt-pcb-check pt-net-convert pt-key-check pt-v3-convert pt-pads-convert)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

if(BUILD_TESTING)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME pt-overlay-tests
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover
                -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p test_legacy_overlays.py)
        set_tests_properties(pt-overlay-tests PROPERTIES TIMEOUT 30)
        add_test(NAME pt-legacy-text-tests
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover
                -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p test_legacy_text.py)
        set_tests_properties(pt-legacy-text-tests PROPERTIES TIMEOUT 30)
        add_test(NAME pt-drill-compare-tests
            COMMAND "${CMAKE_COMMAND}" -E env "PT_PCB_CHECK_EXECUTABLE=$<TARGET_FILE:pt-pcb-check>"
                "${Python3_EXECUTABLE}" -I -B -m unittest discover
                -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p test_compare_drill.py)
        set_tests_properties(pt-drill-compare-tests PROPERTIES TIMEOUT 60)
        if(Python3_VERSION VERSION_GREATER_EQUAL "3.11")
            add_test(NAME pt-package-release-tests
                COMMAND "${Python3_EXECUTABLE}" -I -B -m unittest discover
                    -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p test_package_release.py)
            set_tests_properties(pt-package-release-tests PROPERTIES TIMEOUT 60)
        else()
            message(STATUS "发行打包测试需要 Python 3.11 或更高版本，其他测试不受影响。")
        endif()
    else()
        message(STATUS "未找到 Python 3：跳过覆盖模块、文字、钻孔研究工具及发行打包测试，Qt 应用构建不受影响。")
    endif()
    find_package(Qt6 6.12 REQUIRED COMPONENTS Test)
    qt_add_executable(pt-studio-tests tests/StudioTests.cpp)
    set_target_properties(pt-studio-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-studio-tests PRIVATE pt_core Qt6::Test)
    if(MSVC)
        target_compile_options(pt-studio-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-studio-tests COMMAND pt-studio-tests -o -,txt -o studio-test-results.txt,txt)
    set_tests_properties(pt-studio-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-studio-workflow-tests tests/StudioWorkflowTests.cpp)
    set_target_properties(pt-studio-workflow-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-studio-workflow-tests PRIVATE pt_core Qt6::Test)
    if(MSVC)
        target_compile_options(pt-studio-workflow-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-studio-workflow-tests COMMAND pt-studio-workflow-tests -o -,txt -o studio-workflow-test-results.txt,txt)
    set_tests_properties(pt-studio-workflow-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-pcb-check-tests tests/PcbCheckTests.cpp)
    set_target_properties(pt-pcb-check-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-pcb-check-tests PRIVATE Qt6::Core Qt6::Test)
    add_dependencies(pt-pcb-check-tests pt-pcb-check)
    if(MSVC)
        target_compile_options(pt-pcb-check-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-pcb-check-tests
        COMMAND "${CMAKE_COMMAND}" -E env "PT_PCB_CHECK_EXECUTABLE=$<TARGET_FILE:pt-pcb-check>"
            $<TARGET_FILE:pt-pcb-check-tests> -o -,txt -o pcb-check-test-results.txt,txt)
    set_tests_properties(pt-pcb-check-tests PROPERTIES TIMEOUT 60)
    foreach(test_name IN ITEMS pcb-layout track-placement free-track-codec track-insertion-plan track-placement-controller track-preflight-workflow)
        if(test_name STREQUAL "pcb-layout")
            set(test_source tests/PcbLayoutTests.cpp)
        elseif(test_name STREQUAL "track-placement")
            set(test_source tests/TrackPlacementTests.cpp)
        elseif(test_name STREQUAL "free-track-codec")
            set(test_source tests/FreeTrackCodecTests.cpp)
        elseif(test_name STREQUAL "track-insertion-plan")
            set(test_source tests/TrackInsertionPlanTests.cpp)
        elseif(test_name STREQUAL "track-placement-controller")
            set(test_source tests/TrackPlacementControllerTests.cpp)
        else()
            set(test_source tests/TrackPreflightWorkflowTests.cpp)
        endif()
        qt_add_executable(pt-${test_name}-tests ${test_source})
        set_target_properties(pt-${test_name}-tests PROPERTIES WIN32_EXECUTABLE FALSE)
        target_link_libraries(pt-${test_name}-tests PRIVATE pt_core Qt6::Test)
        if(MSVC)
            target_compile_options(pt-${test_name}-tests PRIVATE /utf-8 /W4 /permissive-)
        endif()
        add_test(NAME pt-${test_name}-tests COMMAND pt-${test_name}-tests -o -,txt -o ${test_name}-test-results.txt,txt)
        set_tests_properties(pt-${test_name}-tests PROPERTIES TIMEOUT 30)
    endforeach()
    foreach(test_name IN ITEMS track-created-writing track-placement-ui track-created-workflow mainwindow-created-save mainwindow-reentry product-track-creation)
        if(test_name STREQUAL "track-created-writing")
            set(test_source tests/TrackCreatedWritingTests.cpp)
            set(test_library pt_core)
        elseif(test_name STREQUAL "track-placement-ui")
            set(test_source tests/TrackPlacementUiTests.cpp)
            set(test_library pt_ui)
        elseif(test_name STREQUAL "mainwindow-created-save")
            set(test_source tests/MainWindowCreatedSaveTests.cpp)
            set(test_library pt_ui)
        elseif(test_name STREQUAL "mainwindow-reentry")
            set(test_source tests/MainWindowReentryTests.cpp)
            set(test_library pt_ui)
        elseif(test_name STREQUAL "product-track-creation")
            if(PT_RENEW_TRACK_CREATION)
                set(test_source tests/ProductTrackCreationTests.cpp)
            else()
                set(test_source tests/ReleaseEditingTests.cpp)
            endif()
            set(test_library pt_ui)
        else()
            set(test_source tests/TrackCreatedWorkflowTests.cpp)
            set(test_library pt_ui)
        endif()
        qt_add_executable(pt-${test_name}-tests ${test_source})
        set_target_properties(pt-${test_name}-tests PROPERTIES WIN32_EXECUTABLE FALSE)
        target_link_libraries(pt-${test_name}-tests PRIVATE ${test_library} Qt6::Test)
        if(MSVC)
            target_compile_options(pt-${test_name}-tests PRIVATE /utf-8 /W4 /permissive-)
        endif()
        add_test(NAME pt-${test_name}-tests COMMAND pt-${test_name}-tests -o -,txt -o ${test_name}-test-results.txt,txt)
        set_tests_properties(pt-${test_name}-tests PROPERTIES TIMEOUT 90)
    endforeach()
    # 显式新增输出同时验证 200000 记录和 64 MiB 字节边界，调试构建需独立预算。
    set_tests_properties(pt-track-created-writing-tests PROPERTIES TIMEOUT 300)
    # 插入预检覆盖真实 200000 条语法记录的容量边界，调试构建需额外预算。
    set_tests_properties(pt-track-insertion-plan-tests PROPERTIES TIMEOUT 180)
    qt_add_executable(pt-track-creation-tests tests/TrackCreationTests.cpp)
    set_target_properties(pt-track-creation-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-track-creation-tests PRIVATE pt_core Qt6::Test)
    if(MSVC)
        target_compile_options(pt-track-creation-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-track-creation-tests COMMAND pt-track-creation-tests -o -,txt -o track-creation-test-results.txt,txt)
    set_tests_properties(pt-track-creation-tests PROPERTIES TIMEOUT 30)
    qt_add_executable(pt-writing-tests tests/WritingTests.cpp)
    set_target_properties(pt-writing-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-writing-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-writing-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-writing-tests COMMAND pt-writing-tests -o -,txt -o writing-test-results.txt,txt)
    set_tests_properties(pt-writing-tests PROPERTIES TIMEOUT 90)
    qt_add_executable(pt-editing-tests tests/EditingTests.cpp)
    set_target_properties(pt-editing-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-editing-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-editing-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-editing-tests COMMAND pt-editing-tests -o -,txt -o editing-test-results.txt,txt)
    set_tests_properties(pt-editing-tests PROPERTIES TIMEOUT 90)
    qt_add_executable(pt-shell-tests tests/ShellTests.cpp)
    set_target_properties(pt-shell-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-shell-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-shell-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-shell-tests COMMAND pt-shell-tests -o -,txt -o shell-test-results.txt,txt)
    set_tests_properties(pt-shell-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-pcb-tests tests/PcbTests.cpp)
    set_target_properties(pt-pcb-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-pcb-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-pcb-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-pcb-tests COMMAND pt-pcb-tests -o -,txt -o pcb-test-results.txt,txt)
    set_tests_properties(pt-pcb-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-selection-tests tests/SelectionTests.cpp)
    set_target_properties(pt-selection-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-selection-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-selection-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-selection-tests COMMAND pt-selection-tests -o -,txt -o selection-test-results.txt,txt)
    set_tests_properties(pt-selection-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-navigation-tests tests/NavigationTests.cpp)
    set_target_properties(pt-navigation-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-navigation-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-navigation-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-navigation-tests COMMAND pt-navigation-tests -o -,txt -o navigation-test-results.txt,txt)
    set_tests_properties(pt-navigation-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-endpoint-snap-tests tests/EndpointSnapTests.cpp)
    set_target_properties(pt-endpoint-snap-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-endpoint-snap-tests PRIVATE pt_ui Qt6::Test)
    if(MSVC)
        target_compile_options(pt-endpoint-snap-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-endpoint-snap-tests COMMAND pt-endpoint-snap-tests -o -,txt -o endpoint-snap-test-results.txt,txt)
    set_tests_properties(pt-endpoint-snap-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-library-tests tests/LibraryTests.cpp)
    set_target_properties(pt-library-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-library-tests PRIVATE pt_ui Qt6::Test)
    add_dependencies(pt-library-tests pt-library-check)
    if(MSVC)
        target_compile_options(pt-library-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-library-tests COMMAND pt-library-tests -o -,txt -o library-test-results.txt,txt)
    set_tests_properties(pt-library-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-netlist-tests tests/NetlistTests.cpp)
    set_target_properties(pt-netlist-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-netlist-tests PRIVATE pt_ui Qt6::Test)
    add_dependencies(pt-netlist-tests pt-netlist-check)
    if(MSVC)
        target_compile_options(pt-netlist-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-netlist-tests COMMAND pt-netlist-tests -o -,txt -o netlist-test-results.txt,txt)
    set_tests_properties(pt-netlist-tests PROPERTIES TIMEOUT 60)
    qt_add_executable(pt-copper-tests tests/CopperTests.cpp)
    set_target_properties(pt-copper-tests PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(pt-copper-tests PRIVATE pt_ui Qt6::Test)
    add_dependencies(pt-copper-tests pt-copper-check)
    if(MSVC)
        target_compile_options(pt-copper-tests PRIVATE /utf-8 /W4 /permissive-)
    endif()
    add_test(NAME pt-copper-tests COMMAND pt-copper-tests -o -,txt -o copper-test-results.txt,txt)
    set_tests_properties(pt-copper-tests PROPERTIES TIMEOUT 60)
endif()

install(TARGETS pt-renew RUNTIME DESTINATION .)
