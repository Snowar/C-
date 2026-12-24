# CMake 从零开始（十七）：开源工程的环境检测与条件编译

> 标签：`#CMake` `#C++` `#开源项目` `#跨平台`

---

## 本篇目标

从这一篇开始读「真实世界」的 `CMakeLists.txt`。像 jsoncpp、libcurl、Qt 这类开源库的配置脚本里，很大篇幅都在做一件事：**探测当前平台与编译器能力，再据此决定编什么、开哪些特性、生成哪份配置头文件**。本篇拆解这套机制。

---

## 一、先认识环境探测产生的变量

执行一次配置后，`CMakeCache.txt` 与 `CMakeFiles/<版本>/` 里已经准备好了大量信息。

### 1.1 系统与主机信息

| 变量 | 含义 |
| --- | --- |
| `CMAKE_HOST_SYSTEM_NAME` / `_VERSION` / `_PROCESSOR` | 运行 CMake 的**主机**信息 |
| `CMAKE_SYSTEM_NAME` / `_VERSION` / `_PROCESSOR` | 代码要运行的**目标平台**（交叉编译时与主机不同） |
| `CMAKE_SIZEOF_VOID_P` | 指针大小，8 为 64 位，4 为 32 位 |
| `WIN32` / `APPLE` / `UNIX` / `CYGWIN` / `MINGW` | 平台布尔变量，`if(WIN32)` 可直接用 |
| `ANDROID` / `IOS` / `EMSCRIPTEN` | 移动端 / Web 平台标志 |

```cmake
if(WIN32)
    target_link_libraries(app PRIVATE ws2_32)
elseif(UNIX)
    target_link_libraries(app PRIVATE pthread)
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(STATUS "64-bit build")
endif()
```

### 1.2 编译器信息

| 变量 | 含义 |
| --- | --- |
| `CMAKE_CXX_COMPILER_ID` | 编译器族：`GNU` / `Clang` / `MSVC` / `AppleClang` |
| `CMAKE_CXX_COMPILER_VERSION` | 版本号，如 `16.2.0` |
| `CMAKE_CXX_COMPILER` | 编译器绝对路径 |
| `CMAKE_CXX_COMPILER_FRONTEND_VARIANT` | 前端风格：`GNU` / `MSVC`（如 clang-cl） |
| `CMAKE_CXX_SIMULATE_ID` | 模拟的编译器（clang-cl 模拟 MSVC） |
| `CMAKE_GENERATOR` / `CMAKE_MAKE_PROGRAM` | 生成器与底层构建工具 |

**判断编译器族要用 `CMAKE_CXX_COMPILER_ID`，不要靠平台变量猜**：Windows 上可能是 MSVC、MinGW GCC、clang-cl 三种 ABI 完全不同的编译器，混用会直接链接失败。

---

## 二、编译器探测到底发生了什么

第 03 篇提过 `project()` 会触发探测，这里把完整链路补全：

**编译器识别与 ABI 探测链路**：

```mermaid
flowchart TD
    A["cmake 根据生成器与 PATH 找候选编译器"] --> B["执行 --version 得出 COMPILER_ID / VERSION"]
    B --> C["编译 CMakeCXXCompilerABI.cpp"]
    C --> D["解析隐式头文件路径、库路径、指针位数"]
    D --> E["用多次 try_compile 探测语言特性与编译选项"]
    E --> F["写入 CMakeCXXCompiler.cmake 与 CMakeCache.txt"]
    F --> G["后续配置直接复用探测结果"]
```

`try_compile()` 是 CMake 做能力探测的底层原语：**尝试编译一小段代码，按成功/失败设置变量**。所有 `Check*` 模块本质上都是它的封装。

---

## 三、Check 系列模块速查

使用前先 `include(<模块名>)`：

```cmake
include(CheckIncludeFileCXX)
include(CheckCXXSymbolExists)
include(CheckCXXSourceCompiles)
include(CheckCXXCompilerFlag)

check_include_file_cxx("filesystem" HAVE_FILESYSTEM)
check_cxx_symbol_exists("getpid" "unistd.h" HAVE_GETPID)
check_cxx_source_compiles("
    #include <filesystem>
    int main() { std::filesystem::path p(\"a\"); return 0; }
" HAVE_STD_FILESYSTEM)
check_cxx_compiler_flag("-Wall" COMPILER_SUPPORTS_WALL)
```

| 模块 | 探测内容 | 典型用途 |
| --- | --- | --- |
| `CheckIncludeFile` / `CheckIncludeFileCXX` | 某个头文件是否存在 | 决定 `#include` 哪份实现 |
| `CheckSymbolExists` / `CheckCXXSymbolExists` | 某个符号/函数是否可用 | 判断系统 API |
| `CheckSourceCompiles` / `CheckCXXSourceCompiles` | 一段代码能否编译 | 判断语言特性、第三方库可用性 |
| `CheckSourceRuns` / `CheckCXXSourceRuns` | 一段代码能否编译并运行 | 判断运行时特性（如字节序） |
| `CheckCompilerFlag` / `CheckCXXCompilerFlag` | 编译选项是否被支持 | 安全添加 `-Wall` / `/W4` |
| `CheckTypeSize` | 某个类型的大小 | 生成配置头文件 |

---

## 四、把探测结果交给源码：configure_file

CMake 探测出 `HAVE_*` 之后，最常见做法是生成一份 `config.h` 给 C++ 源码包含：

```cmake
# CMakeLists.txt
include(CheckIncludeFileCXX)
check_include_file_cxx("filesystem" HAVE_FILESYSTEM)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/include/config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/config.h"
)
target_include_directories(my_lib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
)
```

```c
/* include/config.h.in */
#pragma once
#cmakedefine HAVE_FILESYSTEM 1
```

`#cmakedefine` 的规则很简单：变量为真时生成 `#define HAVE_FILESYSTEM 1`，为假时变成 `/* #undef HAVE_FILESYSTEM */`。源码里就能写：

```cpp
#include "config.h"
#ifdef HAVE_FILESYSTEM
    // 使用 std::filesystem
#else
    // 退化实现
#endif
```

**探测结果 → 条件编译的完整数据流**：

```mermaid
flowchart LR
    A["Check* 模块 / try_compile"] --> B["变量 HAVE_XXX 为 TRUE 或 FALSE"]
    B --> C["configure_file 处理 config.h.in"]
    C --> D["生成 build/generated/config.h"]
    D --> E["#cmakedefine 展开为 #define 或 #undef"]
    E --> F["C++ 源码 #include config.h"]
    F --> G["#ifdef 选择对应实现"]
```

---

## 五、本机实测：看看探测出了什么

在 MSYS2 MinGW64（CMake 4.5.2 + g++ 16.2.0）下配置时，典型输出是：

```text
-- The C compiler identification is GNU 16.2.0
-- The CXX compiler identification is GNU 16.2.0
-- Detecting CXX compiler ABI info - done
-- Detecting CXX compile features - done
```

用一小段脚本打印关键变量：

```cmake
message(STATUS "SYSTEM=${CMAKE_SYSTEM_NAME} PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "COMPILER=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "GENERATOR=${CMAKE_GENERATOR}")
message(STATUS "WIN32=${WIN32} MINGW=${MINGW}")
```

输出：

```text
-- SYSTEM=Windows-10.0.26300 PROCESSOR=x86_64
-- COMPILER=GNU 16.2.0
-- GENERATOR=Ninja
-- WIN32=1 MINGW=1
```

注意 `WIN32=1` 和 `MINGW=1` 同时成立——所以判断 MinGW 要单独写 `if(MINGW)`，不能简单认为 Windows 就是 MSVC。

---

## 六、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 改了编译器选项但探测结果没变 | `CMakeCache.txt` 缓存了上次结果 | 删除构建目录重新配置，或 `cmake -U <变量>` 清掉指定缓存 |
| `check_cxx_source_compiles` 总是失败 | 没链上所需库 | 先设置 `CMAKE_REQUIRED_LIBRARIES` / `CMAKE_REQUIRED_INCLUDES` |
| 交叉编译时探测到主机能力 | 没设工具链文件 | 用 `-DCMAKE_TOOLCHAIN_FILE=...`，并让 `CMAKE_SYSTEM_NAME` 与目标一致 |
| `configure_file` 生成的文件找不到 | 生成目录没加到 `target_include_directories` | 把 `${CMAKE_CURRENT_BINARY_DIR}/generated` 加进 `PUBLIC` 或 `PRIVATE` 头文件路径 |

---

## 下一篇

第 18 篇讲 **pkg-config 与 jsoncpp 实战**：当第三方库只提供 `.pc` 文件而没有 CMake 配置文件时，怎么把它干净地接进现代 CMake 目标体系。
