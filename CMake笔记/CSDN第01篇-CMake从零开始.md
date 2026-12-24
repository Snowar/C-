# CMake 从零开始（一）：为什么需要 CMake、安装、三大命令行工具与 Hello World

> 标签：`#CMake` `#C++` `#构建工具` `#工程化` `#VSCode` `#MinGW` `#Ninja`
> 建议专栏：CMake 从零到开源项目实战
> 本机环境：Windows / MSYS2 MinGW64（g++ 16.2.0）· CMake 4.5.2 · Ninja 1.13.2 · VSCode + CMake Tools 1.25.10

---

## 写在前面

本人计算机专业在校生，正在准备 C++ 后端实习。除了算法和八股，工程化能力也是面试里实打实的加分项：能不能把多模块工程搭起来、把第三方库接进来、把测试和打包跑通，CMake 几乎是绕不开的一环。

从今天起，我把 CMake 的系统学习整理成 CSDN 连载，共 20 篇，按「入门与工具链 → 目标/属性/API 三大核心与属性传递 → 库的发布与依赖查找 → 脚本语法 → 开源项目实战」的顺序推进。每篇坚持三件事：**把概念讲透、给出能跑通的最小示例、附上本机真实终端输出**。本篇先把「为什么需要 CMake」和「第一次构建 Hello World」完整走一遍，最后还会给出全程在 VSCode 里操作的配置。

---

## 一、手写构建到底难在哪

### 1.1 两个平台，两套构建方式

在没有 CMake 的年代，编译一个 C/C++ 工程通常是这样的：

| 平台 | 人工要做的事 | 然后 |
| --- | --- | --- |
| Linux | 手写 `Makefile` | 执行 `make` 编译链接 |
| Windows | 在 Visual Studio 里逐个配置工程属性（头文件路径、宏、库路径、链接库……） | 点击编译 |

先明确一个容易混淆的说法：日常说「构建」，很多时候指的就是「编译」这个动作（准确地说是编译 + 链接等一整套产出可执行程序/库的过程）。而构建配置，就是通过变量、路径、规则告诉编译器和链接器「去哪找头文件、编译哪些源文件、链接哪些库、输出到哪」。

### 1.2 两个最大的构建难题

1. **跨平台问题**：同一份代码要适配 Linux / Windows / macOS，就得**为不同平台分别手动编写对应的构建配置文件**，维护成本成倍上升。
2. **Makefile 语法复杂**：命令、依赖、隐式规则、变量展开混在一起，中大型项目手写 Makefile **基本不现实**，更别提接入第三方库时还得手动排查头文件路径和链接依赖。

### 1.3 一个类比：手工雕刻 → 雕刻模具 → 批量生产

```text
纯手工一个个雕刻月饼   ≈  手写 Makefile / 手工配 IDE 工程属性
先雕一个模具           ≈  写一份 CMakeLists.txt（用 CMake 语法描述构建规则）
用模具批量生产月饼     ≈  CMake 自动生成各平台对应的构建配置文件
```

所以 **CMake 的核心功能只有一句话：自动生成各个构建系统对应的配置文件**。

```text
                 ┌──────────────────────────┐
                 │     CMakeLists.txt       │
                 │  （一份跨平台的构建描述）   │
                 └────────────┬─────────────┘
                              │ CMake 自动生成
        ┌─────────────────────┼─────────────────────┐
        ▼                     ▼                     ▼
 Linux: Makefile        Windows: .vcxproj      Ninja: build.ninja
 由 make 执行           由 MSBuild / VS 执行    由 ninja 执行
```

它不直接编译代码，而是「构建系统的生成器」——这也是「一份配置、多处构建」的由来。

### 1.4 CMake 的优势与 IDE 支持

| 维度 | 传统方式 | 使用 CMake | 带来的收益 |
| --- | --- | --- | --- |
| 跨平台构建 | 人工编辑 Makefile 等配置文件 | 自动生成构建配置文件 | 一处配置、多处构建 |
| 语法与上手 | Makefile 语法复杂，编写困难 | 语法简单，表达能力强 | 大幅减少学习成本，提升研发效率 |
| 依赖/包管理 | 手动查找、配置头文件和库路径 | 自动查找包、声明依赖目标 | 包管理规范化 |
| IDE 适配 | 每个 IDE 有自己的构建方式 | 各主流 IDE 均支持 CMake 构建 | 一处配置、多 IDE 支持 |

主流 IDE 的 CMake 支持情况：

| IDE | 对 CMake 的支持 |
| --- | --- |
| Visual Studio | 原生支持（CMake 设置 / CMakePresets） |
| Visual Studio Code | CMake Tools 扩展 |
| CLion | 原生以 CMake 作为项目模型 |
| Cursor 等 AI IDE | 兼容 VS Code 的 CMake Tools 扩展 |

**结论**：CMake 语法简单上手、功能强大、使用广泛，已经是 C/C++ 事实上的构建标准，也是非常重要的 C/C++ 工程管理工具。学好 CMake，不但能让 C/C++ 工程更优雅高效，也能直接提升个人竞争力。

---

**从源码到可执行文件的完整链路**：

```mermaid
flowchart LR
    A["源码 main.cpp"] --> B["CMakeLists.txt"]
    B --> C["CMake 配置"]
    C --> D{"生成器"}
    D -->|"Ninja"| E1["build.ninja"]
    D -->|"Makefile"| E2["Makefile"]
    D -->|"Visual Studio"| E3[".sln / .vcxproj"]
    E1 --> F["编译器 g++ / cl.exe"]
    E2 --> F
    E3 --> F
    A --> F
    F --> G["目标文件 .o / .obj"]
    G --> H["链接器"]
    H --> I["可执行文件 main.exe"]
```

## 二、安装与版本要求

先确认本机版本：

```bash
cmake --version
```

本系列统一以 **CMake 3.18 作为最低版本要求**。原因是 3.18 之后的现代 CMake 能力（目标属性、导出安装、`find_package` Config 模式、`CMakePresets.json` 等）已经比较完整，再低就会遇到大量历史兼容差异。

需要注意的是，Linux 各发行版仓库预装的 CMake 版本往往偏低（例如 Ubuntu 20.04 自带 3.16），不够用时应去 CMake 官网下载新版二进制或添加 Kitware 的 APT 仓库；Windows 下可直接安装官方 MSI 或 ZIP，并把 `bin` 加入 PATH。

我本机的实测结果：

```text
cmake version 4.5.2
g++.exe (Rev7, Built by MSYS2 project) 16.2.0
1.13.2
```

即 CMake 4.5.2 + MinGW64 g++ 16.2.0 + Ninja 1.13.2，满足最低要求。本系列所有示例统一写 `cmake_minimum_required(VERSION 3.18)`，从 3.18 到 4.x 都可直接通过。

---

## 三、Hello World：三步构建流程

最小工程的构建可以拆成清晰的三步：

1. **编写 CMake 配置文件**：在 `CMakeLists.txt` 中定义要生成的**目标**以及对应的源代码列表；
2. **使用 cmake 生成构建系统**：根据本机环境生成 Makefile（或 Ninja / VS 工程等）；
3. **使用 make / ninja 编译工程**：真正调用编译器、链接器产出可执行程序。

### 3.1 目录结构

```text
hello_world/
├── CMakeLists.txt
└── main.cpp
```

### 3.2 `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.18)
project(HELLO LANGUAGES CXX)

add_executable(main main.cpp)
```

逐条说明：

- `cmake_minimum_required(VERSION 3.18)`：**必须放在顶层 CMakeLists.txt 的第一条、且在 `project()` 之前**。它同时决定启用哪一档 policy（策略）行为，第 03 篇会详细展开。作用是检查本地 CMake 版本是否足够，不够就立即停止并报错，避免用旧版本跑出新写法的诡异问题。
- `project(HELLO LANGUAGES CXX)`：声明工程名与启用的语言（这里只启用 C++），触发编译器探测。
- `add_executable(main main.cpp)`：声明一个名为 `main` 的**可执行目标**，源文件为 `main.cpp`。CMake 会据此生成对应的编译、链接规则。

### 3.3 第一个关键问题：「目标（Target）」是什么？

**目标（Target）就是构建系统要产出的东西**——一个可执行程序（`add_executable` 创建），或者一个静态库/动态库/接口库（`add_library` 创建）。它是 CMake 组织构建的基本单元：头文件路径、编译宏、链接依赖、安装规则，最终都是挂到某个目标上的。这个概念会在第 06 篇「目标 + 属性 + API」里彻底展开。

---

## 四、三大命令行工具与完整流程

从 IDE 或终端到最终产物的完整链路：

```text
IDE / 终端
   │
   ├─ 1. CMake 配置阶段（检测编译器、平台、依赖，写 CMakeCache.txt）
   ├─ 2. CMake 生成阶段（生成 Makefile / build.ninja / .vcxproj）
   ├─ 3. make / ninja 编译和链接（产出可执行程序或库）
   ├─ 4. CTest 集成测试
   ├─ 5. install 本地安装
   └─ 6. CPack 打包发布
```

对应的**三大命令行工具**分工：

| 工具 | 负责什么 |
| --- | --- |
| `cmake(1)` | 生成构建系统、编译和链接（跨平台封装）、本地安装、`--help`、脚本模式、命令行模式 |
| `ctest(1)` | 运行集成测试 |
| `cpack(1)` | 把安装结果打成安装包/压缩包 |

记住 `cmake / ctest / cpack` 这三个名字，整个工具面就基本齐了。

---

**三大命令行工具在完整生命周期中的位置**：

```mermaid
flowchart LR
    A["cmake -S . -B build<br/>配置：探测环境、生成构建系统"] --> B["cmake --build build<br/>构建：编译 + 链接"]
    B --> C["ctest --test-dir build<br/>测试：运行注册用例"]
    B --> D["cmake --install build<br/>安装：拷贝产物到 prefix"]
    D --> E["cpack<br/>打包：生成 ZIP / NSIS 安装包"]
    F["cmake -P script.cmake<br/>脚本模式：不构建"] -.-> G["独立执行 CMake 脚本"]
```

## 五、源内构建 vs 源外构建，以及 CMakeCache.txt

### 5.1 两种构建方式

- **源内构建（In-Source）**：直接在源码目录执行 `cmake .`，生成的 `Makefile`、`CMakeCache.txt`、`CMakeFiles/` 会和 `CMakeLists.txt`、`main.cpp` 混在一起。
- **源外构建（Out-of-Source）**：单独建一个 `build/` 目录，进入后再配置：

```bash
cd build
cmake ../
# 或更推荐的跨平台写法
cmake -S <源码目录> -B <构建目录>
```

一个非常实用的判别方法：

| 目录 | 标志性文件 |
| --- | --- |
| 源码树（Source Tree） | 顶层 `CMakeLists.txt` |
| 构建树（Build Tree） | `CMakeCache.txt` |

`CMakeCache.txt` 是 CMake 的「配置缓存」，记录了这次配置探测到的所有关键结果。本机实测的关键字段：

```text
CMAKE_HOME_DIRECTORY:INTERNAL=E:/.../cmake-learning/day01
CMAKE_MAKE_PROGRAM:FILEPATH=C:/Users/dream/msys64/mingw64/bin/ninja.exe
CMAKE_CXX_COMPILER:FILEPATH=C:/Users/dream/msys64/mingw64/bin/c++.exe
CMAKE_LINKER:FILEPATH=C:/Users/dream/msys64/mingw64/bin/ld.exe
```

可以看到：源码在哪、用哪个构建工具、用哪个编译器、用哪个链接器，全被 CMake 探测并固化下来了。这也解释了为什么**换编译器/生成器时不能直接复用旧 `build/`，必须删掉重新配置**——缓存里存的是上一次的结果。

### 5.2 编译相关命令

```bash
make                 # 在 build/ 下用原生构建工具
cmake --build .      # CMake 封装的跨平台构建命令（推荐）
make clean           # 清理编译产物
```

`cmake --build` 的好处是与生成器无关：背后是 Make、Ninja 还是 MSBuild，命令都一样。

---

## 六、CTest / install / CPack 先混个脸熟

在正式展开之前，先记住整条发布链路「长什么样」，第 02 篇再逐条拆开练：

**测试**：用 `include(CTest)` 开启测试，用 `add_test(NAME Case_Add COMMAND testAdd)` 注册测试用例，然后执行 `ctest` 或 `make test`。

**安装**：用 `install(TARGETS main DESTINATION bin)` 声明安装规则，然后执行 `cmake --install .`（或 `make install`）。Linux 下默认装到 `/usr/local/bin/main`，因为要写系统目录，通常需要 `sudo cmake --install .`。

**打包**：执行 `cpack` 生成安装包。这里有一个高频踩坑：

```text
CMake Error at .../build/cmake_install.cmake:69 (file):
  file failed to open for writing (Permission denied):
    .../build/install_manifest.txt
```

原因是 `make install` 以 root 身份执行后生成了属于 root 的 `install_manifest.txt`（记录已安装文件清单），普通用户再跑 `cpack` 时，cpack 会去执行 `cmake_install.cmake` 并读写这个文件，于是权限不足。这个细节说明：**cpack 并不是凭空打包，它会走一遍安装逻辑**。

---

## 七、脚本模式：不构建，只跑脚本

除构建模式外，`cmake` 还有**脚本模式**：

```bash
cmake -P <file.cmake>
```

它的特点是：**不会生成构建产物，也不会生成中间过程**，适合处理各种与构建系统无关的自动化任务——环境检查、文件处理、部署打包等。比如 `cmake_install.cmake` 就是被 Makefile 的 `install` 规则通过 `${CMAKE_COMMAND} -P cmake_install.cmake` 调用执行的。

配套的还有 `cmake -E` 命令行工具集（不依赖系统命令，跨平台），常用如 `cmake -E echo`、`cmake -E copy`、`cmake -E make_directory`、`cmake -E remove`、`cmake -E capabilities` 等。在跨平台项目里，用 `cmake -E` 替代 `cp`/`mkdir`/`rm` 能省掉大量平台差异。

---

## 八、本机完整实测：Windows + MinGW64 + Ninja

下面把上面的流程在本机（Windows MSYS2 MinGW64 + Ninja）完整跑一遍。

### 8.1 文件

`day01/CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.18)
project(HelloCMake LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(hello_cmake main.cpp)
```

> 比最小示例多两行 C++ 标准设置，用来固定 C++17 且要求不支持就报错；后续讲目标属性时也可以改写成 `set_target_properties(... CXX_STANDARD 17 ...)`。

`day01/main.cpp`：

```cpp
#include <iostream>

int main() {
    std::cout << "Hello, CMake!" << std::endl;
    return 0;
}
```

### 8.2 配置（生成构建系统）

```bash
cmake -S day01 -B day01/build -G Ninja
```

实测输出：

```text
-- The CXX compiler identification is GNU 16.2.0
-- Detecting CXX compiler ABI info
-- Detecting CXX compiler ABI info - done
-- Check for working CXX compiler: C:/Users/dream/msys64/mingw64/bin/c++.exe - skipped
-- Detecting CXX compile features
-- Detecting CXX compile features - done
-- Configuring done (0.2s)
-- Generating done (0.1s)
-- Build files have been written to: .../cmake-learning/day01/build
```

对应「配置阶段 + 生成阶段」，同时自动完成了编译器识别与 ABI 探测（第 17 篇会专门拆解这个过程）。`-G Ninja` 相当于选择生成器；不写则由 CMake 选默认生成器。

### 8.3 构建与运行

```bash
cmake --build day01/build
./day01/build/hello_cmake.exe
```

实测输出：

```text
[1/2] Building CXX object CMakeFiles/hello_cmake.dir/main.cpp.obj
[2/2] Linking CXX executable hello_cmake.exe
Hello, CMake!
```

### 8.4 建议顺手做的一件事

在 `build/` 里打开 `CMakeCache.txt`，搜一下 `CMAKE_HOME_DIRECTORY`、`CMAKE_MAKE_PROGRAM`、`CMAKE_LINKER`，你就能直观理解「CMake 到底替我们记录了什么」。另外在项目根目录 `.gitignore` 中加上 `build/`，养成源码外构建的习惯。

---

## 九、能不能全程在 VSCode 里解决？可以

**完全可以，而且推荐这么做。** 本机已安装 `ms-vscode.cmake-tools`（1.25.10）与 `ms-vscode.cpptools`（1.35.6），配置好后，配置、构建、运行、调试、CTest 测试都能在 VSCode 界面里点按钮完成，不必每次手敲命令。

### 9.1 用 CMakePresets.json 固化环境（推荐）

在项目根目录放一份 `CMakePresets.json`，把编译器、生成器、构建目录、构建类型全部写死。CMake Tools 会自动识别预设，不再需要手动选 Kit，队友拉下代码也能一键复现：

```json
{
  "version": 3,
  "cmakeMinimumRequired": { "major": 3, "minor": 18, "patch": 0 },
  "configurePresets": [
    {
      "name": "mingw-ninja",
      "displayName": "MinGW64 Ninja Debug",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build/${presetName}",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug",
        "CMAKE_CXX_COMPILER": "C:/Users/dream/msys64/mingw64/bin/g++.exe",
        "CMAKE_C_COMPILER": "C:/Users/dream/msys64/mingw64/bin/gcc.exe"
      }
    },
    {
      "name": "mingw-ninja-release",
      "displayName": "MinGW64 Ninja Release",
      "inherits": "mingw-ninja",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "Release" }
    }
  ],
  "buildPresets": [
    { "name": "mingw-ninja", "configurePreset": "mingw-ninja" },
    { "name": "mingw-ninja-release", "configurePreset": "mingw-ninja-release" }
  ],
  "testPresets": [
    {
      "name": "mingw-ninja",
      "configurePreset": "mingw-ninja",
      "output": { "outputOnFailure": true }
    }
  ]
}
```

对应命令（VSCode 按钮背后做的就是这些事）：

```bash
cmake --preset mingw-ninja            # 配置
cmake --build --preset mingw-ninja    # 构建
ctest --preset mingw-ninja            # 测试
```

### 9.2 VSCode 设置

`.vscode/settings.json`：

```json
{
  "cmake.configureOnOpen": true,
  "cmake.useCMakePresets": "auto",
  "C_Cpp.default.cppStandard": "c++17",
  "C_Cpp.default.compilerPath": "C:/Users/dream/msys64/mingw64/bin/g++.exe",
  "C_Cpp.default.intelliSenseMode": "windows-gcc-x64"
}
```

这样打开项目时会自动配置，代码补全、跳转、诊断也走 MinGW64 的 g++，不会出现「CMake 用 MinGW 编译、IntelliSense 却按 MSVC 解析」导致的满屏红线。

### 9.3 界面按钮与命令行的一一对应

安装 CMake Tools 后，VSCode 底部状态栏会出现这些控件：

| VSCode 操作 | 背后等价命令 |
| --- | --- |
| 选择 Configure Preset（`mingw-ninja`） | 选择 `CMakePresets.json` 中的配置 |
| `CMake: Configure`（状态栏配置按钮） | `cmake --preset mingw-ninja` |
| `CMake: Build`（状态栏 Build / 锤子图标） | `cmake --build --preset mingw-ninja` |
| `CMake: Run Tests`（测试图标） | `ctest --preset mingw-ninja` |
| `CMake: Set Launch/Debug Target` + F5 | 用 gdb 调试指定目标 |
| `CMake: Clean Rebuild` | 清空构建目录并重新配置、构建 |

### 9.4 一键调试

`.vscode/launch.json`（本机 gdb 18.1）：

```json
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "Debug CMake Target",
      "type": "cppdbg",
      "request": "launch",
      "program": "${command:cmake.launchTargetPath}",
      "args": [],
      "stopAtEntry": false,
      "cwd": "${workspaceFolder}",
      "externalConsole": false,
      "MIMode": "gdb",
      "miDebuggerPath": "C:/Users/dream/msys64/mingw64/bin/gdb.exe",
      "setupCommands": [
        {
          "description": "Enable pretty-printing for gdb",
          "text": "-enable-pretty-printing",
          "ignoreFailures": true
        }
      ]
    }
  ]
}
```

`${command:cmake.launchTargetPath}` 会自动指向当前选中的 CMake 目标的可执行文件，切换目标不用改 `launch.json`。如果程序需要在独立控制台窗口运行，把 `externalConsole` 改为 `true`。

### 9.5 哪些事仍建议用 VSCode 内置终端

CMake Tools 主要覆盖「配置 / 构建 / 测试 / 调试」，下面这些在内置终端里执行更直接，也可以写进 `.vscode/tasks.json` 做成一键任务：

```bash
cmake --install build/mingw-ninja --prefix ./install_out   # 指定前缀安装
cpack --config build/mingw-ninja/CPackConfig.cmake         # 打包
cmake -P script.cmake                                      # 脚本模式
```

> 建议的学习方式：**前两篇先手敲命令行把流程走明白，再用 VSCode 按钮提效**。知道按钮背后发生了什么，遇到红色报错时才不会无从下手。

---

## 十、CMake 4.x 的一处版本坑

本机 CMake 是 4.5.2。有一个高频踩坑要提前说：**CMake 4.0 起移除了对 `cmake_minimum_required(VERSION < 3.5)` 的兼容**。照老博客抄 `VERSION 2.8` 会直接失败：

```text
CMake Error at CMakeLists.txt:1 (cmake_minimum_required):
  Compatibility with CMake < 3.5 has been removed from CMake.
```

所以请统一从 `3.18` 起步，既满足现代 CMake 特性要求，也完全兼容 4.x。

---

## 十一、本系列 20 篇目录

| 篇号 | 主题 |
| --- | --- |
| **01（本篇）** | 为什么需要 CMake、安装、三大工具、Hello World 与 VSCode 全流程 |
| 02 | CTest、`install`、`CPack` 与脚本模式 |
| 03 | `cmake_minimum_required` 与 `project`、编译器探测过程 |
| 04 | `include`、`install`、`add_executable` |
| 05 | 静态库与构建目录 |
| 06 | 现代 CMake 三大核心：目标、属性、API |
| 07 | `target_include_directories` 与 `target_link_libraries` |
| 08 | 属性传递机制：`PRIVATE` / `INTERFACE` / `PUBLIC` |
| 09 | `add_subdirectory` 与静态库输出路径定位 |
| 10 | 基于目标的库发布与使用全流程 |
| 11 | `export` 与 `install(EXPORT)` |
| 12 | 静态库/动态库差异、rpath 与动态库查找 |
| 13 | `find_package` 的 Module 模式与 Config 模式 |
| 14 | `message` 与三种变量、作用域 |
| 15 | `if` 表达式与变量引用 |
| 16 | `foreach`、函数与脚本控制流 |
| 17 | 读开源项目：环境检测与变量定义 |
| 18 | 功能开关、集成测试与 pkg-config |
| 19 | 读开源项目：构建选项、安装与导出 |
| 20 | Qt 组件查找过程分析与全系列总结 |

**下一篇**把 `add_test` / `ctest`、`install`、`cpack` 和 `cmake -P` 脚本模式逐个跑通，顺便复现 `install_manifest.txt` 权限坑，并给出 VSCode 里点按钮跑测试的做法。

---

## 参考

- CMake 官方文档：[https://cmake.org/cmake/help/latest/](https://cmake.org/cmake/help/latest/)

如果这篇对你有帮助，欢迎点赞收藏追更；也欢迎在评论区交流你在 Windows / Linux 下配置 CMake 时遇到的坑。
