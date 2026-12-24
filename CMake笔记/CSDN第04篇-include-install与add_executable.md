# CMake 从零开始（四）：`include`、`install`、`add_executable`

> 标签：`#CMake` `#C++` `#构建工具`
> 环境：CMake 4.5.2 / MinGW64 / Ninja

---

## 本篇目标

有了 `cmake_minimum_required` 和 `project`，接下来要真正声明构建目标、拆分配置文件、声明安装产物。本篇把 `include`、`install`、`add_executable` 三个高频命令的常用写法和易错点一次讲清。

---

## 一、`include`：加载 CMake 脚本或模块

### 1.1 两种加载对象

```cmake
include(<file|module> [OPTIONAL] [RESULT_VARIABLE <var>]
        [NO_POLICY_SCOPE])
```

`include` 既可以直接包含一个 `.cmake` 文件路径，也可以按「模块名」查找：

```cmake
# 1. 包含本项目的脚本文件（相对路径基于当前 CMakeLists.txt 所在目录）
include(cmake/compiler_flags.cmake)

# 2. 包含 CMake 内置模块
include(CTest)
include(CPack)
include(CMakePackageConfigHelpers)

# 3. 找不到也不报错，用变量拿到结果
include(cmake/optional.cmake OPTIONAL RESULT_VARIABLE inc_result)
if(NOT inc_result STREQUAL "NOTFOUND")
    message(STATUS "optional.cmake loaded")
endif()
```

按模块名查找时会先看 `CMAKE_MODULE_PATH`，再找 CMake 安装目录下的 `Modules/`。因此项目里自定义 `FindXXX.cmake` 时，常见写法是：

```cmake
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
find_package(XXX REQUIRED)
```

### 1.2 与 `add_subdirectory` 的区别

| 命令 | 作用 | 是否新建作用域 |
| --- | --- | --- |
| `include(file.cmake)` | 在**当前目录作用域**内执行脚本，变量和目标对当前目录可见 | 否（策略作用域默认隔离，可加 `NO_POLICY_SCOPE`） |
| `add_subdirectory(dir)` | 进入子目录执行其 `CMakeLists.txt` | 是（见第 09 篇） |

**通俗区分**：`include` 像 C/C++ 的 `#include`，把代码就地展开；`add_subdirectory` 像进入一个独立的子工程，有新的变量作用域。

### 1.3 防止重复包含

被多次 `include` 的脚本，用 `include_guard` 保护：

```cmake
include_guard(GLOBAL)   # 整个工程只执行一次
# 或 include_guard(DIRECTORY)  # 每个目录作用域执行一次
```

这在多个子目录都 `include(cmake/common.cmake)` 时能避免重复定义函数和变量。

---

## 二、`install`：安装规则的完整视图

第 02 篇已经用过 `install(TARGETS ...)` 和 `install(DIRECTORY ...)`，这里把常用形式整理成速查表：

| 签名 | 用途 | 示例 |
| --- | --- | --- |
| `install(TARGETS ...)` | 安装目标产物并可选导出 | `install(TARGETS app RUNTIME DESTINATION bin)` |
| `install(FILES ...)` | 安装单个/多个文件 | `install(FILES README.md DESTINATION share/doc/Demo)` |
| `install(PROGRAMS ...)` | 安装可执行脚本并自动加执行权限 | `install(PROGRAMS scripts/run.sh DESTINATION bin)` |
| `install(DIRECTORY ...)` | 安装整个目录树 | `install(DIRECTORY include/ DESTINATION include)` |
| `install(EXPORT ...)` | 安装目标导出集合，生成 `XXXTargets.cmake` | 第 11 篇详述 |

### 2.1 目录尾斜杠的差别

```cmake
install(DIRECTORY include/  DESTINATION include)  # 把 include 里的内容装进 include
install(DIRECTORY include   DESTINATION include)  # 连 include 目录本身一起装进去
```

前者安装结果是 `<prefix>/include/mathlib/math.h`，后者会变成 `<prefix>/include/include/mathlib/math.h`——少一个斜杠就会多一层目录，非常容易踩。

### 2.2 额外常用参数

```cmake
install(FILES config/default.ini
    DESTINATION etc/Demo
    CONFIGURATIONS Release
    OPTIONAL
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
```

- `CONFIGURATIONS`：仅在某些构建类型安装（多配置生成器尤其有用）；
- `OPTIONAL`：源文件不存在时跳过而不报错；
- `PERMISSIONS`：显式指定安装后的文件权限（Linux/macOS）；
- `RENAME`：安装时改名。

### 2.3 `install()` 只在安装阶段执行

一个常见误解：写 `install(TARGETS ...)` 会在 `cmake --build` 时把文件复制到安装目录吗？**不会**。它只是在构建系统里生成 `cmake_install.cmake` 脚本；只有执行 `cmake --install`（或 `make install`）时才会真正拷贝文件。

---

## 三、`add_executable`：声明可执行目标

### 3.1 基本形式

```cmake
add_executable(<name> [WIN32] [MACOSX_BUNDLE]
               [EXCLUDE_FROM_ALL]
               [source1] [source2] ...)
```

`demo/app/CMakeLists.txt`：

```cmake
add_executable(demo_app main.cpp)
target_link_libraries(demo_app PRIVATE mathlib)
```

要点：

- `<name>` 是**目标名**，也是生成的可执行文件名（可用 `OUTPUT_NAME` 属性改）；
- `WIN32`：在 Windows 上生成 GUI 子系统程序（入口为 `WinMain`，不弹控制台窗口），其他平台无效；
- `MACOSX_BUNDLE`：macOS 上生成 `.app` 包；
- `EXCLUDE_FROM_ALL`：默认 `cmake --build` 时不构建它，需要显式 `--target <name>`（常用于示例、工具程序）；
- 现代 CMake 推荐把源文件写全并尽量不用 `file(GLOB)` 自动收集源文件——新增文件后 GLOB 不会自动触发重新配置，容易漏编，除非配合 `CONFIGURE_DEPENDS`（CMake 3.12+）且清楚其代价。

### 3.2 控制输出路径

默认产物位置由生成器决定：Ninja/Make 下通常在对应子目录（如 `build/app/demo_app.exe`），Visual Studio 下在 `build/Release/`、`build/Debug/`。要统一输出目录，有两种方式：

**目录级（对该目录及子目录生效）**：

```cmake
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
```

**目标级（更精细）**：

```cmake
set_target_properties(demo_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    OUTPUT_NAME "my_demo")
```

> 多配置生成器（VS / Xcode）下，CMake 会自动在指定目录后追加 `Debug/`、`Release/` 子目录，除非用生成器表达式 `$<CONFIG>` 自行区分。

### 3.3 给可执行文件挂属性

`add_executable` 只是创建目标，编译选项、宏定义、头文件路径、链接库都应该用 `target_*` 系列挂到目标上（第 07 篇展开）：

```cmake
target_compile_features(demo_app PRIVATE cxx_std_17)
target_compile_definitions(demo_app PRIVATE DEMO_ENABLE_LOG=1)
target_compile_options(demo_app PRIVATE -Wall -Wextra)
```

---

**三个命令分别在哪一阶段生效**：

```mermaid
sequenceDiagram
    participant U as 用户
    participant C as CMake 配置阶段
    participant B as 构建阶段
    participant I as 安装阶段
    U->>C: cmake -S . -B build
    C->>C: include 加载脚本或模块
    C->>C: add_executable 声明目标与源文件
    C->>C: install 仅记录安装规则
    U->>B: cmake --build build
    B->>B: 编译源文件并链接生成可执行文件
    U->>I: cmake --install build --prefix P
    I->>I: 按 install 规则拷贝文件到 P
```

## 四、把三个命令串起来看

一份典型的最小结构：

```cmake
cmake_minimum_required(VERSION 3.18)
project(Demo VERSION 1.2.3 LANGUAGES CXX)

include(cmake/common.cmake)          # 加载公共配置
add_executable(demo_app app/main.cpp)
target_link_libraries(demo_app PRIVATE mathlib)

set_target_properties(demo_app PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
install(TARGETS demo_app RUNTIME DESTINATION bin)
```

一句话概括三者职责：**`include` 组织脚本、`add_executable` 定义要产出的东西、`install` 定义交付时要拷到哪**。

---

## 下一篇

可执行目标只是开始，工程里更常见的是把通用功能抽成库。下一篇从 `my_math` 静态库入手，讲清 `add_library(STATIC)` 与构建目录的关系。
