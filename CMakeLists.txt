cmake_minimum_required(VERSION 3.31)

project(
    AutoMinecraftServer
    VERSION 1.0
    LANGUAGES CXX
)

find_package(WolfSSL REQUIRED)
find_package(libzip REQUIRED)

file(GLOB_RECURSE SOURCES "${AutoMinecraftServer_SOURCE_DIR}/AutoMinecraftServer/*.cpp")

add_executable(AutoMinecraftServer ${SOURCES})
target_include_directories(AutoMinecraftServer PUBLIC "${AutoMinecraftServer_SOURCE_DIR}/AutoMinecraftServer")
target_compile_features(AutoMinecraftServer PUBLIC cxx_std_17)
target_link_libraries(AutoMinecraftServer PUBLIC wolfssl::wolfssl libzip::zip)
target_compile_definitions(AutoMinecraftServer PRIVATE CPPHTTPLIB_WOLFSSL_SUPPORT)