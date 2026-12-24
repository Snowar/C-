# CMake 从零开始（三）：`cmake_minimum_required` 与 `project`，以及编译器探测全过程

> 标签：`#CMake` `#C++` `#编译器` `#工程化`
> 环境：CMake 4.5.2 / MinGW64 g++ 16.2.0 / Ninja 1.13.2

---

## 本篇目标

几乎每份 `CMakeLists.txt` 的前两行都是 `cmake_minimum_required` 和 `project`。这两行看着简单，却决定了「用哪一档规则解释这份脚本」和「CMake 怎么探测编译器」。把它们搞明白，很多玄学报错就能自己定位了。

---

## 一、`cmake_minimum_required`：不只是版本号检查

### 1.1 标准写法

```cmake
cmake_minimum_required(VERSION 3.18)
```

更完整的语法是：

```cmake
cmake_minimum_required(VERSION <min>[...<max>] [FATAL_ERROR])
```

- `<min>`：所需的最低 CMake 版本；
- `<min>...<max>`：版本区间写法，表示「至少 `<min>`，但按 `<max>` 及更早的策略行为运行」，常用于需要兼容新旧 CMake 的开源库；
- 它**必须出现在顶层 `CMakeLists.txt` 的第一条命令，并且早于 `project()`**。子目录里也可以写，但只对该子目录及更深层生效。

### 1.2 它真正做了什么：切换 policy（策略）

CMake 为了保持向后兼容，把历次不兼容的行为变更都编成编号策略 `CMP0001`、`CMP0054`、`CMP0148`……`cmake_minimum_required` 的作用之一就是：**把所有编号小于对应 CMake 版本引入的策略设为 NEW，大于它的设为 WARN/OLD**。

举例：CMake 3.18 引入的策略全部按新行为生效，而 4.x 新增的策略会发出警告，让你有机会逐步适配。所以版本号不是随便填的——填得太低，会沿袭一堆老行为；填得太高，低版本 CMake 直接无法配置。

可以用 `cmake --help-policy CMPxxxx` 查看单条策略说明，用 `cmake --help-manual cmake-policies` 查看策略总表。

### 1.3 CMake 4.x 的重要变化

从 CMake 4.0 起，**对 `< 3.5` 的兼容被移除**。照老博客写 `VERSION 2.8` 会直接失败：

```text
CMake Error at CMakeLists.txt:1 (cmake_minimum_required):
  Compatibility with CMake < 3.5 has been removed from CMake.

  Update the VERSION argument <min> value.  Or, use the <min>...<max> syntax
  to tell CMake that the project requires at least <min> but has been updated
  to work with policies introduced by <max> or earlier.

  Or, add -DCMAKE_POLICY_VERSION_MINIMUM=3.5 to try configuring anyway.
```

如果临时要构建不愿改的老项目，可以加 `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` 强行放行；自己的新项目请统一从 `3.18` 起步。

---

**版本声明如何影响策略（Policy）**：

```mermaid
flowchart TD
    A["cmake_minimum_required VERSION 3.18"] --> B["与当前 CMake 版本比较"]
    B -->|"版本过高"| C["报错停止"]
    B -->|"满足要求"| D["按声明版本设定策略默认值"]
    D --> E["旧策略：兼容历史行为"]
    D --> F["新策略：启用现代行为"]
    E --> G["后续命令按这套策略解释"]
    F --> G
    H["CMake 4.x"] -.->|"移除对低于 3.5 的兼容"| I["写 VERSION 2.8 直接报错"]
```

## 二、`project()`：声明工程，触发探测

### 2.1 完整语法

```cmake
project(<PROJECT-NAME>
        [VERSION <major>[.<minor>[.<patch>[.<tweak>]]]]
        [DESCRIPTION <project-description-string>]
        [HOMEPAGE_URL <url-string>]
        [LANGUAGES <language-name>...])
```

最常用的组合：

```cmake
project(Demo VERSION 1.2.3 LANGUAGES CXX)
```

### 2.2 它定义了哪些变量

调用后会生成一批变量，写代码、写版本文件、生成 pkg-config 时都会用到：

| 变量 | 含义 |
| --- | --- |
| `PROJECT_NAME` | 工程名，顶层与子目录一致（顶层名另有 `CMAKE_PROJECT_NAME`） |
| `PROJECT_VERSION` / `PROJECT_VERSION_MAJOR/MINOR/PATCH/TWEAK` | 版本号及分段 |
| `PROJECT_DESCRIPTION` / `PROJECT_HOMEPAGE_URL` | 描述与主页 |
| `CMAKE_PROJECT_VERSION` | 顶层工程版本 |
| `PROJECT_SOURCE_DIR` / `PROJECT_BINARY_DIR` | 工程源码目录与构建目录 |
| `CMAKE_SOURCE_DIR` / `CMAKE_BINARY_DIR` | 顶层源码目录与构建目录 |

注意 `PROJECT_SOURCE_DIR` 在多 `project()` 调用或 `add_subdirectory()` 中的行为与 `CMAKE_SOURCE_DIR` 不同，第 09 篇会专门对比。

### 2.3 `VERSION` 有什么实际用途

版本号不只是给人看的，它会实实在在参与构建：

1. 传给 `write_basic_package_version_file()` 生成版本文件，让下游 `find_package(Demo 1.2 CONFIG REQUIRED)` 能做版本匹配；
2. 传给 CPack 生成 `Demo-1.2.3-win64.zip` 这样的包名（第 02 篇实测过）；
3. 设置动态库版本与 SONAME：

```cmake
set_target_properties(mylib PROPERTIES
    VERSION   ${PROJECT_VERSION}      # 文件名里的完整版本，如 libmylib.so.1.2.3
    SOVERSION ${PROJECT_VERSION_MAJOR}) # SONAME，如 libmylib.so.1
```

4. 生成头文件里的版本宏（配合 `configure_file`）：

```cmake
configure_file(cmake/version.h.in "${CMAKE_CURRENT_BINARY_DIR}/version.h" @ONLY)
```

### 2.4 `LANGUAGES` 为什么要显式写

不写 `LANGUAGES` 时，CMake 默认启用 `C` 和 `CXX`，也就是说它会去探测两个编译器。纯 C++ 项目显式写 `LANGUAGES CXX`：

- 少一次 C 编译器探测，配置更快；
- 在只装了 C++ 编译器的环境里不会因为找不到 C 编译器而失败；
- 语义更清晰，别人一眼看出这是 C++ 工程。

从 CMake 3.25 起，`CXX_STANDARD` 还可以设为 `26`，直接支持 C++26 模式。

---

## 三、编译器探测到底发生了什么

执行 `cmake -S ... -B ...` 时看到的这几行输出：

```text
-- The CXX compiler identification is GNU 16.2.0
-- Detecting CXX compiler ABI info
-- Detecting CXX compiler ABI info - done
-- Check for working CXX compiler: C:/Users/dream/msys64/mingw64/bin/c++.exe - skipped
-- Detecting CXX compile features
-- Detecting CXX compile features - done
```

背后是 CMake 的一套标准探测流程：

1. **确定生成器与构建工具**：根据 `-G` 或默认生成器，找到 `CMAKE_MAKE_PROGRAM`（本机为 `ninja.exe`）；
2. **找编译器**：按生成器与 PATH 查找 C/C++ 编译器，对候选编译器做版本探测，得到 `CMAKE_CXX_COMPILER_ID`（如 `GNU`、`Clang`、`MSVC`）与 `CMAKE_CXX_COMPILER_VERSION`；
3. **ABI 探测**：编译一个小型 `CMakeCXXCompilerABI.cpp`，解析输出得到隐式头文件/库搜索路径、目标平台位数、C++ 标准库路径等；
4. **编译特性探测**：测试编译器支持哪些 `-std=`、特性宏，记录到 `CMakeCXXCompiler.cmake`；
5. **落盘缓存**：结果写入 `CMakeCache.txt` 与 `build/CMakeFiles/<CMake版本>/CMakeCXXCompiler.cmake`，后续配置直接复用，不再重复探测。

本机 `CMakeCache.txt` 中实测可见：

```text
CMAKE_CXX_COMPILER:FILEPATH=C:/Users/dream/msys64/mingw64/bin/c++.exe
CMAKE_LINKER:FILEPATH=C:/Users/dream/msys64/mingw64/bin/ld.exe
CMAKE_MAKE_PROGRAM:FILEPATH=C:/Users/dream/msys64/mingw64/bin/ninja.exe
CMAKE_HOME_DIRECTORY:INTERNAL=E:/.../cmake-learning/day01
```

在 `build/CMakeFiles/<版本>/CMakeCXXCompiler.cmake` 中还能看到 `CMAKE_CXX_COMPILER_ID "GNU"`、`CMAKE_CXX_COMPILER_VERSION "16.2.0"`、`CMAKE_CXX_COMPILER_ABI` 等详细信息——**排查「CMake 怎么认错了编译器」时，第一个该看的就是这个文件**。

### 3.1 与平台有关的常用变量

| 变量 | 含义 |
| --- | --- |
| `CMAKE_HOST_SYSTEM_NAME` / `_VERSION` / `_PROCESSOR` | 运行 CMake 的「主机」信息 |
| `CMAKE_SYSTEM_NAME` / `_VERSION` / `_PROCESSOR` | 目标平台信息（交叉编译时与主机不同） |
| `CMAKE_GENERATOR` | 当前生成器名，如 `Ninja`、`Unix Makefiles` |
| `CMAKE_BUILD_TYPE` | 单配置生成器下的构建类型：`Debug` / `Release` / `RelWithDebInfo` / `MinSizeRel` |
| `CMAKE_CXX_COMPILER_ID` | 编译器族：`GNU` / `Clang` / `MSVC` 等 |

例如按编译器设置警告选项：

```cmake
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(demo_app PRIVATE -Wall -Wextra)
elseif(MSVC)
    target_compile_options(demo_app PRIVATE /W4)
endif()
```

---

**`project()` 触发的编译器探测链路**：

```mermaid
flowchart TD
    A["project(xxx LANGUAGES CXX)"] --> B["按生成器寻找候选编译器"]
    B --> C["执行 --version 得出 COMPILER_ID / VERSION"]
    C --> D["编译 ABI 探测源文件"]
    D --> E["解析隐式头文件路径、库路径、位数"]
    E --> F["多次 try_compile 探测语言特性"]
    F --> G["写入 CMakeCXXCompiler.cmake 与 CMakeCache.txt"]
    G --> H["后续配置复用探测结果"]
```

## 四、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `cmake_minimum_required should be called before project` | 顺序写反 | 把 `cmake_minimum_required` 放第一行 |
| 换了 MinGW/MSVC 后报一堆 `undefined reference` | 旧 `build/CMakeCache.txt` 缓存了上一次的编译器 | 删除 `build/` 重新配置 |
| `Could not find CMAKE_CXX_COMPILER` | 编译器不在 PATH，或生成器与编译器不匹配 | 配置时显式传 `-DCMAKE_CXX_COMPILER=<路径>` |
| 系统里 CMake 版本太低 | Linux 发行版自带旧版 | 官网安装新版或用 Kitware APT 仓库 |

---

## 下一篇

`project()` 之后是三个最基础也最容易用错的命令：`include`、`install`、`add_executable`。下一篇逐个拆解它们的常用签名与输出路径控制。
