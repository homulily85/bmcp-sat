cmake_minimum_required(VERSION 3.14)
project(bmcp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)
include_directories(external/cadical/include)
include_directories(src)

set(CADICAL_LIB ${CMAKE_SOURCE_DIR}/external/cadical/libcadical.a)

include(FetchContent)
FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/heads/main.zip
)

include(FetchContent)
FetchContent_Declare(
        argparse
        GIT_REPOSITORY https://github.com/p-ranav/argparse.git
)
FetchContent_MakeAvailable(argparse)

FetchContent_MakeAvailable(googletest)

set(SOLVER_SOURCES
        src/sat_solver/SatSolver.cpp
        src/sat_solver/Cadical.cpp
        src/sat_solver/Cadical.h
        src/sat_solver/Kissat.cpp
        src/sat_solver/Kissat.h
)

set(UTILITY_SOURCES
        src/utility/Graph.h
        src/utility/Graph.cpp
)

set(METHOD_SOURCES
        src/bmcp_solver/BMCPSolver.cpp
        src/bmcp_solver/BMCPSolver.h
        src/bmcp_solver/method/GreaterMethod.cpp
        src/bmcp_solver/method/GreaterMethod.h
        src/bmcp_solver/method/StaircaseMethod.cpp
        src/bmcp_solver/method/StaircaseMethod.h

)

set(ENCODER_SOURCES
        src/card_encoder/clset.hh
        src/card_encoder/common.hh
        src/card_encoder/ptypes.hh
        src/card_encoder/seqcounter.hh
        src/card_encoder/utils.hh
)

add_executable(bmcp
        src/main.cpp
        ${SOLVER_SOURCES}
        ${UTILITY_SOURCES}
        ${METHOD_SOURCES}
        ${ENCODER_SOURCES}
)

target_compile_definitions(bmcp PRIVATE
        KISSAT_PATH="${CMAKE_SOURCE_DIR}/bin/kissat"
)

target_link_libraries(bmcp PRIVATE ${CADICAL_LIB})
target_link_libraries(bmcp PRIVATE argparse)

enable_testing()

add_executable(bmcp_tests

        ${SOLVER_SOURCES}
        ${UTILITY_SOURCES}
        ${METHOD_SOURCES}
)

target_compile_definitions(bmcp_tests PRIVATE
        KISSAT_PATH="${CMAKE_SOURCE_DIR}/bin/kissat"
)

target_link_libraries(bmcp_tests
        PRIVATE
        ${CADICAL_LIB}
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(bmcp_tests)

add_custom_command(
        TARGET bmcp_tests
        POST_BUILD
        COMMAND ctest --output-on-failure
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "------------------ RUNNING UNIT TESTS ------------------"
        VERBATIM
)
