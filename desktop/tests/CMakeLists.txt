find_package(Qt6 REQUIRED COMPONENTS Test)

set(DOCFORGE_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
set(DOCFORGE_FIXTURE_STAMP "${DOCFORGE_FIXTURE_DIR}/.generated")

add_custom_command(
    OUTPUT "${DOCFORGE_FIXTURE_STAMP}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DOCFORGE_FIXTURE_DIR}"
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/generate.py"
            "${DOCFORGE_FIXTURE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E touch "${DOCFORGE_FIXTURE_STAMP}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/generate.py"
    COMMENT "Generating synthetic PDF fixtures"
    VERBATIM)
add_custom_target(docforge_fixtures DEPENDS "${DOCFORGE_FIXTURE_STAMP}")

function(docforge_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE docforge_desktop_lib Qt6::Test)
    target_compile_definitions(${name} PRIVATE
        DOCFORGE_FIXTURE_DIR="${DOCFORGE_FIXTURE_DIR}"
        DOCFORGE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    add_dependencies(${name} docforge_fixtures)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/profiles/${name}/config;DOCFORGE_DESKTOP_HOME=${CMAKE_CURRENT_BINARY_DIR}/profiles/${name}"
        TIMEOUT 300)
endfunction()

docforge_add_test(tst_pageselection)
docforge_add_test(tst_pageplan)
docforge_add_test(tst_viewlayout)
docforge_add_test(tst_storage)
docforge_add_test(tst_capabilities)
docforge_add_test(tst_processrunner)
docforge_add_test(tst_processing)
docforge_add_test(tst_pdfview)
docforge_add_test(tst_pdftab)
docforge_add_test(tst_mainwindow)
docforge_add_test(tst_editor)
docforge_add_test(tst_editorexport)
docforge_add_test(tst_editorui)
docforge_add_test(tst_editorworkflow)
docforge_add_test(tst_nativeworkflow)
docforge_add_test(tst_geometryworkflow)
docforge_add_test(tst_organizerworkflow)
docforge_add_test(tst_libraryworkflow)
docforge_add_test(tst_annotationworkflow)
docforge_add_test(tst_newdocument)
docforge_add_test(tst_documenttools)
# Performance executable is built but not registered as a CTest case.
add_executable(docforge_performance bench_performance.cpp)
target_link_libraries(docforge_performance PRIVATE docforge_desktop_lib Qt6::Test)
target_compile_definitions(docforge_performance PRIVATE
    DOCFORGE_FIXTURE_DIR="${DOCFORGE_FIXTURE_DIR}"
    DOCFORGE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_dependencies(docforge_performance docforge_fixtures)
docforge_add_test(tst_workflow)
docforge_add_test(tst_lifecycle)
docforge_add_test(tst_printing)
docforge_add_test(tst_editoraids)
