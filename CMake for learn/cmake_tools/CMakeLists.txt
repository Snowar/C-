#1.设置最低CMake版本
cmake_minimum_required(VERSION 3.18)

#2.设置项目名称
project(Testcmake_tools)

#3,添加构建目标
add_executable(Testcmake_tools main.cpp)

#4.集成单元测试
include(CTest)
add_test(
    NAME testAdd
    COMMAND Testcmake_tools
)

#5.本地安装
include(GNUInstallDirs)
install(TARGETS Testcmake_tools)

#6.打包
include(CPack)