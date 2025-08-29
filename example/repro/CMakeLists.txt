cmake_minimum_required(VERSION 3.16)
project(beast_pmd_repro LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 这两个任选其一传入：
# -DBOOST_SRC=<boost 超级仓库根目录>（已执行 b2 headers / 可选 b2 stage）
# 或
# -DBOOST_PREFIX=<安装前缀>
set(BOOST_SRC "" CACHE PATH "Boost superproject root (with ./boost after `b2 headers`)")
set(BOOST_PREFIX "" CACHE PATH "Boost install prefix")

# 解析 include/lib 路径
unset(BOOST_INC)
unset(BOOST_LIB)

if(BOOST_SRC)
  # 源码树模式
  set(BOOST_INC "${BOOST_SRC}")                 # 这里直接包含 $BOOST_SRC/boost/...
  set(BOOST_LIB "${BOOST_SRC}/stage/lib")       # 库来自 stage/lib
  if(NOT EXISTS "${BOOST_INC}/boost/beast/core.hpp")
    message(FATAL_ERROR
      "Boost headers not found at ${BOOST_INC}/boost/...; run `b2 headers` in ${BOOST_SRC}")
  endif()
elseif(BOOST_PREFIX)
  # 安装前缀模式
  set(BOOST_INC "${BOOST_PREFIX}/include")
  set(BOOST_LIB "${BOOST_PREFIX}/lib")
  if(NOT EXISTS "${BOOST_INC}/boost/beast/core.hpp")
    message(FATAL_ERROR
      "Boost headers not found at ${BOOST_INC}/boost/...; reinstall headers to the prefix")
  endif()
else()
  # 自动尝试：优先用环境变量 BOOST_SRC，其次 $HOME/opt/boost-dev
  if(DEFINED ENV{BOOST_SRC} AND EXISTS "$ENV{BOOST_SRC}/boost/beast/core.hpp")
    set(BOOST_INC "$ENV{BOOST_SRC}")
    set(BOOST_LIB "$ENV{BOOST_SRC}/stage/lib")
  elseif(DEFINED ENV{HOME} AND EXISTS "$ENV{HOME}/opt/boost-dev/include/boost/beast/core.hpp")
    set(BOOST_INC "$ENV{HOME}/opt/boost-dev/include")
    set(BOOST_LIB "$ENV{HOME}/opt/boost-dev/lib")
  else()
    message(FATAL_ERROR
      "Set -DBOOST_SRC=<boost superproject root> (after `b2 headers`) "
      "or -DBOOST_PREFIX=<install prefix>.")
  endif()
endif()

message(STATUS "Using BOOST_INC=${BOOST_INC}")
message(STATUS "Using BOOST_LIB=${BOOST_LIB}")

find_package(Threads REQUIRED)
find_package(OpenSSL QUIET)

# ---- 定义接口库，集中注入 include/lib/link 规则 ----
add_library(lib-asio INTERFACE)
target_include_directories(lib-asio INTERFACE "${BOOST_INC}")
target_link_directories(lib-asio INTERFACE "${BOOST_LIB}")

# Boost.System（Beast/Asio 需要）
find_library(BOOST_SYSTEM_LIB NAMES boost_system PATHS "${BOOST_LIB}" NO_DEFAULT_PATH)
if(BOOST_SYSTEM_LIB)
  target_link_libraries(lib-asio INTERFACE "${BOOST_SYSTEM_LIB}")
else()
  # 若上面没找到，依赖 -L${BOOST_LIB} 后用普通名解析
  target_link_libraries(lib-asio INTERFACE boost_system)
endif()
target_link_libraries(lib-asio INTERFACE Threads::Threads)
if(OpenSSL_FOUND)
  target_link_libraries(lib-asio INTERFACE OpenSSL::SSL OpenSSL::Crypto)
endif()

# Beast 是 header-only，复用 asio 的设置
add_library(lib-beast INTERFACE)
target_link_libraries(lib-beast INTERFACE lib-asio)

# 让可执行文件运行时能直接找到 stage/lib 或 prefix/lib
add_link_options("-Wl,-rpath,${BOOST_LIB}")

# ---- 你的四个可执行文件，保持原样 ----
add_executable (beast_pmd_server server_smallbuf.cpp)
target_link_libraries(beast_pmd_server PRIVATE lib-beast lib-asio)

add_executable (beast_pmd_client_raw client_raw_replay.cpp)
target_link_libraries(beast_pmd_client_raw PRIVATE lib-asio)

add_executable (beast_pmd_server_writer server_pmd_writer.cpp)
target_link_libraries(beast_pmd_server_writer PRIVATE lib-beast lib-asio)

add_executable (beast_pmd_client_smallbuf client_smallbuf.cpp)
target_link_libraries(beast_pmd_client_smallbuf PRIVATE lib-beast lib-asio)
