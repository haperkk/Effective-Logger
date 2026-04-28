include_guard(GLOBAL)

# 下载并配置 Google Test
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

# 收集所有测试源文件
set(TEST_SRCS
    test_mmap_buffer.cc
    test_compression.cc
    test_crypt.cc
    test_formatter.cc
    test_thread_pool.cc
    test_async_file_sink.cc
)

add_executable(logger_tests ${TEST_SRCS})

target_include_directories(logger_tests PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/logger
    ${CMAKE_SOURCE_DIR}/logger/third_party/protobuf
    ${CMAKE_SOURCE_DIR}/logger/third_party/fmt/include
    ${CMAKE_SOURCE_DIR}/logger/third_party/cryptopp_cmake
    ${CMAKE_BINARY_DIR}
)

target_link_libraries(logger_tests PRIVATE
    logger
    GTest::gtest_main
    GTest::gmock_main
)

include(GoogleTest)
gtest_discover_tests(logger_tests)
