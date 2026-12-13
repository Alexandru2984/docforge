cmake_minimum_required(VERSION 3.25)

project(DocForgeDesktop
    VERSION 0.6.1
    DESCRIPTION "DocForge Desktop - native local-first document processing"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.6 REQUIRED COMPONENTS
    Core Gui Widgets Network Sql Pdf PdfWidgets Svg Concurrent PrintSupport
    LinguistTools)
find_package(qpdf REQUIRED)

add_library(docforge_desktop_lib STATIC
    src/app/Application.cpp
    src/app/Icons.cpp
    src/app/Theme.cpp
    src/core/AppPaths.cpp
    src/core/Database.cpp
    src/core/BackupService.cpp
    src/core/DocumentLifecycle.cpp
    src/core/PagePlan.cpp
    src/core/PageSelection.cpp
    src/core/RecentFilesModel.cpp
    src/core/Settings.cpp
    src/editor/AnnotationService.cpp
    src/editor/EditorDocument.cpp
    src/editor/EditorExport.cpp
    src/editor/EditorInspector.cpp
    src/editor/EditorLayers.cpp
    src/editor/EditorObject.cpp
    src/editor/EditorOverlay.cpp
    src/editor/EditorText.cpp
    src/editor/NativeText.cpp
    src/flow/FlowDocument.cpp
    src/pdf/PdfTab.cpp
    src/pdf/PdfView.cpp
    src/pdf/ThumbnailList.cpp
    src/pdf/ViewLayout.cpp
    src/processing/Capabilities.cpp
    src/processing/HelperRuntime.cpp
    src/processing/ImageService.cpp
    src/processing/InspectionService.cpp
    src/processing/JobManager.cpp
    src/processing/Operation.cpp
    src/processing/PrintService.cpp
    src/processing/ReconstructionService.cpp
    src/processing/ProcessRunner.cpp
    src/processing/Processor.cpp
    src/workflow/Workflow.cpp
    src/workflow/WorkflowExecutor.cpp
    src/workflow/BatchExecutor.cpp
    src/ui/AnnotationDialog.cpp
    src/ui/AnnotationManagerDialog.cpp
    src/ui/DependenciesDialog.cpp
    src/ui/BackupDialog.cpp
    src/ui/CommandPaletteDialog.cpp
    src/ui/AttachmentManagerDialog.cpp
    src/ui/BatchDialog.cpp
    src/ui/DocumentPropertiesDialog.cpp
    src/ui/DocumentToolsDialog.cpp
    src/ui/WorkflowParamEditor.cpp
    src/ui/WorkflowStudioDialog.cpp
    src/ui/FormDialog.cpp
    src/ui/ImageEditDialog.cpp
    src/ui/PdfaValidationDialog.cpp
    src/ui/PrintDialog.cpp
    src/ui/TechnicalInspectorDialog.cpp
    src/ui/TrashDialog.cpp
    src/ui/VersionHistoryDialog.cpp
    src/ui/DraftsDialog.cpp
    src/ui/HomeWidget.cpp
    src/ui/JobCenterDialog.cpp
    src/ui/LibraryWidget.cpp
    src/ui/MainWindow.cpp
    src/ui/NewDocumentDialog.cpp
    src/ui/PageOrganizerDialog.cpp
    src/ui/ToolDialogs.cpp
    resources/docforge.qrc
)

target_include_directories(docforge_desktop_lib PUBLIC src)
target_link_libraries(docforge_desktop_lib PUBLIC
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::Sql
    Qt6::Pdf Qt6::PdfWidgets Qt6::Svg Qt6::Concurrent Qt6::PrintSupport
    qpdf::libqpdf)
target_compile_definitions(docforge_desktop_lib PUBLIC
    DOCFORGE_DESKTOP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(docforge_desktop_lib PRIVATE /W4 /wd4100)
else()
    target_compile_options(docforge_desktop_lib PRIVATE
        -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

qt_add_lrelease(docforge_desktop_lib
    TS_FILES translations/docforge_ro.ts
    QM_FILES_OUTPUT_VARIABLE df_qm_files)
if(df_qm_files)
    qt_add_resources(docforge_desktop_lib "translations"
        PREFIX "/i18n"
        BASE "${CMAKE_CURRENT_BINARY_DIR}"
        FILES ${df_qm_files})
endif()

qt_add_executable(docforge-desktop
    src/main.cpp)
target_link_libraries(docforge-desktop PRIVATE docforge_desktop_lib)
set_target_properties(docforge-desktop PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.docforge.desktop"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS docforge-desktop
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/docforge-desktop.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES resources/icons/docforge.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME docforge-desktop.svg)

option(DOCFORGE_BUILD_TESTS "Build desktop tests" ON)
if(DOCFORGE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "DocForge Desktop ${PROJECT_VERSION}: Qt ${Qt6_VERSION}, qpdf ${qpdf_VERSION}")
