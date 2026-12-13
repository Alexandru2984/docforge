cmake_minimum_required(VERSION 3.25)
project(DocForge VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O2 -g -DNDEBUG")
add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter)

find_package(Drogon REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(PostgreSQL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PQXX REQUIRED IMPORTED_TARGET libpqxx)
pkg_check_modules(ARGON2 REQUIRED IMPORTED_TARGET libargon2)
find_library(MAGIC_LIBRARY magic REQUIRED)
find_package(Threads REQUIRED)

set(DF_COMMON_LIBS
  Drogon::Drogon
  PkgConfig::PQXX
  PkgConfig::ARGON2
  OpenSSL::SSL
  OpenSSL::Crypto
  PostgreSQL::PostgreSQL
  ${MAGIC_LIBRARY}
  Threads::Threads
)

add_library(docforge_core STATIC
  backend/src/core/config.cc
  backend/src/core/util.cc
  backend/src/core/db.cc
  backend/src/core/storage.cc
  backend/src/core/settings.cc
  backend/src/core/auth.cc
  backend/src/core/otp.cc
  backend/src/core/mailer.cc
  backend/src/core/jobs.cc
  backend/src/core/documents.cc
  backend/src/core/drafts.cc
  backend/src/core/page_plan.cc
  backend/src/core/workflow_spec.cc
  backend/src/core/workflows.cc
  backend/src/core/json.cc
  backend/src/core/zip.cc
)
target_include_directories(docforge_core PUBLIC backend/src)
target_link_libraries(docforge_core PUBLIC ${DF_COMMON_LIBS})

add_executable(docforge-api
  backend/src/api/main.cc
  backend/src/api/state.cc
  backend/src/api/helpers.cc
  backend/src/api/routes_auth.cc
  backend/src/api/routes_docs.cc
  backend/src/api/routes_drafts.cc
  backend/src/api/routes_shares.cc
  backend/src/api/routes_jobs.cc
  backend/src/api/routes_workflows.cc
  backend/src/api/routes_admin.cc
  backend/src/api/routes_public.cc
)
target_link_libraries(docforge-api PRIVATE docforge_core)
target_compile_definitions(docforge-api PRIVATE DOCFORGE_VERSION="${PROJECT_VERSION}")

add_executable(docforge-worker
  backend/src/worker/main.cc
  backend/src/worker/processors.cc
  backend/src/worker/exec.cc
)
target_link_libraries(docforge-worker PRIVATE docforge_core)

enable_testing()
find_package(GTest QUIET)
if(GTest_FOUND)
  add_executable(docforge-tests backend/tests/unit_tests.cc
    backend/tests/lifecycle_tests.cc backend/src/worker/exec.cc)
  target_link_libraries(docforge-tests PRIVATE docforge_core GTest::gtest GTest::gtest_main)
  add_test(NAME unit COMMAND docforge-tests)
  add_executable(docforge-db-tests backend/tests/job_lifecycle_tests.cc)
  target_link_libraries(docforge-db-tests PRIVATE docforge_core GTest::gtest)
  add_test(NAME job-lifecycle COMMAND docforge-db-tests)
  set_tests_properties(job-lifecycle PROPERTIES SKIP_RETURN_CODE 77)
else()
  message(STATUS "GoogleTest not found; unit test target skipped")
endif()

install(TARGETS docforge-api docforge-worker RUNTIME DESTINATION bin)
install(DIRECTORY tools/ DESTINATION helpers FILES_MATCHING PATTERN "*.py")
install(DIRECTORY migrations/ DESTINATION share/docforge/migrations FILES_MATCHING PATTERN "*.sql")
install(PROGRAMS scripts/backup.sh scripts/verify-backup.py DESTINATION libexec)
install(FILES docs/openapi.yaml DESTINATION share/docforge)
