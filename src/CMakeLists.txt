include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/src)

# ======================== MySQL Connector/C++ ========================
# 自动查找 MySQL Connector/C++ 的安装路径
find_path(MYSQL_INCLUDE_DIR NAMES mysql/jdbc.h
    PATHS /usr/include/mysql-cppconn-8 /usr/include /usr/local/include
    PATH_SUFFIXES mysql-cppconn-8 mysql-cppconn
)
if(MYSQL_INCLUDE_DIR)
    include_directories(${MYSQL_INCLUDE_DIR})
    message(STATUS "MySQL Connector/C++ 头文件：${MYSQL_INCLUDE_DIR}")
else()
    message(WARNING "未找到 MySQL Connector/C++ 头文件，请安装 libmysqlcppconn-dev")
endif()

find_library(MYSQL_JDBC_LIB NAMES mysqlcppconn
    PATHS /usr/lib/x86_64-linux-gnu /usr/lib /usr/local/lib
)
find_library(REDIS_PP_LIB redis++)
find_library(HIREDIS_LIB hiredis)

# ======================== Tcp/Reactor 核心库 ========================
add_subdirectory(reactor)

# ======================== 主程序 ========================
add_executable(
    main 
    main.cc 
    http/HttpRequest.cc
    http/HttpResponse.cc
    http/HttpContext.cc
    http/HttpServer.cc
    http/HttpConnection.cc
    http/StaticFileHandler.cc
    Utils/Base62.cc
    db/MySQLPool.cc
    db/MySQLConnectionGuard.cc
    db/RedisManager.cc
    db/ShortLinkManager.cc
    http/HttpRouter.cc
    Service/ShortUrlService.cc
)

target_link_libraries(main PRIVATE reactor ${MYSQL_JDBC_LIB} ${REDIS_PP_LIB} ${HIREDIS_LIB})
target_compile_definitions(main PRIVATE CONFIG_PATH="${PROJECT_SOURCE_DIR}/config.json")
target_compile_definitions(main PRIVATE STATIC_DIR="${PROJECT_SOURCE_DIR}/static/")

# # ======================== 单元测试 ========================
# option(BUILD_TESTS "构建单元测试" ON)
# if(BUILD_TESTS)
#     enable_testing()
#     add_executable(
#         test_shortlink
#         test/test_main.cc
#         test/test_base62.cc
#         test/test_router.cc
#         Utils/Base62.cc
#         http/HttpRouter.cc
#         http/HttpRequest.cc
#         http/HttpResponse.cc
#     )
#     target_include_directories(test_shortlink PRIVATE
#         ${PROJECT_SOURCE_DIR}/src
#         ${PROJECT_SOURCE_DIR}/src/include
#     )
#     target_link_libraries(test_shortlink PRIVATE spdlog::spdlog)
#     add_test(NAME ShortLinkTests COMMAND test_shortlink)
#     message(STATUS "单元测试已启用：test_shortlink")
# endif()