cmake_minimum_required(VERSION 3.25)

project(
	TradeEmpire
	VERSION 0.10.0
	LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if("${PROJECT_SOURCE_DIR}" STREQUAL "${PROJECT_BINARY_DIR}")
	message(FATAL_ERROR "In-source builds are not allowed; use a build directory.")
endif()

# The pure market tests can be built on any platform, without Skyrim or SKSE.
# Normal builds (including the existing Windows CI job) also run these tests.
option(TRADE_EMPIRE_TESTS_ONLY "Build and test the standalone market model only" OFF)
add_executable(TradeEmpireMarketTests tests/market_tests.cpp)
target_include_directories(TradeEmpireMarketTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(TradeEmpireMarketTests PRIVATE NOMINMAX)
add_custom_target(check_market ALL
	COMMAND "$<TARGET_FILE:TradeEmpireMarketTests>"
	DEPENDS TradeEmpireMarketTests
	VERBATIM
)
enable_testing()
add_test(NAME MarketModel COMMAND TradeEmpireMarketTests)
if(TRADE_EMPIRE_TESTS_ONLY)
	return()
endif()

# Anniversary-layout Skyrim only (1.6.629+, including 1.7.104), same as TogetherSync.
set(ENABLE_SKYRIM_SE OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/lib/commonlibsse-ng" CommonLibSSE EXCLUDE_FROM_ALL)
get_target_property(COMMONLIB_SRC_DIR CommonLibSSE SOURCE_DIR)
include("${COMMONLIB_SRC_DIR}/cmake/CommonLibSSE.cmake")

set(SOURCES
	src/main.cpp
	src/Settings.cpp
	src/Catalog.cpp
	src/State.cpp
	src/Simulation.cpp
	src/Shops.cpp
	src/Menus.cpp
	src/Serialization.cpp
	src/Coop.cpp
	src/Net.cpp
	src/ItemCodec.cpp
)

add_commonlibsse_plugin(${PROJECT_NAME}
	AUTHOR "Eoinknd16"
	SOURCES ${SOURCES}
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_definitions(${PROJECT_NAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_precompile_headers(${PROJECT_NAME} PRIVATE include/PCH.h)

if(MSVC)
	target_compile_options(${PROJECT_NAME} PRIVATE /permissive- /utf-8 /Zc:preprocessor /Zi)
	target_link_options(${PROJECT_NAME} PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF)
endif()

# Ready-to-install mod folder:
#   dist/Data/SKSE/Plugins/TradeEmpire.dll (+ .pdb)
#   dist/Data/MCM/Config/TradeEmpire/{config.json,settings.ini}
# CI adds dist/Data/TradeEmpire.esp (tools/make_esp.py) and dist/Data/Scripts/*.pex (papyrus/).
set(DIST_DATA "${CMAKE_CURRENT_SOURCE_DIR}/dist/Data")
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${DIST_DATA}/SKSE/Plugins"
	COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${DIST_DATA}/SKSE/Plugins"
	COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:${PROJECT_NAME}>" "${DIST_DATA}/SKSE/Plugins"
	COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/package/Meshes" "${DIST_DATA}/Meshes"
	COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/package/MCM" "${DIST_DATA}/MCM"
	VERBATIM
)
