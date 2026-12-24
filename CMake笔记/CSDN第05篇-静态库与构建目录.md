# CMake 从零开始（五）：静态库与构建目录

> 标签：`#CMake` `#C++` `#静态库` `#构建工具`
> 配套示例：`demo/mathlib/`

---

## 本篇目标

把公共代码抽成静态库，是学习 CMake 从「单文件」迈向「多模块工程」的第一步。本篇用 `demo/mathlib` 讲清 `add_library(STATIC)`、库产物路径、以及源码树与构建树的关系。

---

## 一、静态库是什么

静态库（Windows `.lib` / Linux `.a`）本质上是**一组编译好的目标文件（`.o` / `.obj`）的归档包**，由 `ar`（MSVC 下是 `lib.exe`）打包而成。

它的关键特征：

- **编译时独立生成，链接时才参与符号解析**：库本身不链接，不依赖其他库；
- **链接器按引用从中抽取所需的目标文件**，并最终把它们写进可执行文件；
- 每个使用静态库的程序都拥有一份库代码副本，运行时不依赖外部库文件；
- 如果静态库 A 用到静态库 B，链接顺序有要求：使用者一般要写在被依赖者前面（如 `target_link_libraries(app PRIVATE A B)`），否则 GNU `ld` 可能报 `undefined reference`。现代 CMake 通过目标依赖传递自动帮你排好顺序（第 08 篇讲原理）。

---

## 二、用 `add_library` 声明静态库

`demo/mathlib/CMakeLists.txt`：

```cmake
add_library(mathlib STATIC src/math.cpp)

target_include_directories(mathlib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)

target_compile_features(mathlib PUBLIC cxx_std_17)
```

头文件 `demo/mathlib/include/mathlib/math.h`：

```cpp
#pragma once

namespace mathlib {
int add(int a, int b);
int sub(int a, int b);
}
```

实现 `demo/mathlib/src/math.cpp`：

```cpp
#include "mathlib/math.h"

namespace mathlib {
int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
}
```

注意三点：

1. `STATIC` 显式指定生成静态库；如果**省略 `STATIC/SHARED` 关键字**，则由全局开关 `BUILD_SHARED_LIBS` 决定（ON 生成动态库，OFF 生成静态库），这是很多开源项目让用户切换库类型的标准做法：
   ```cmake
   option(BUILD_SHARED_LIBS "Build shared libraries" OFF)
   add_library(mathlib src/math.cpp)   # 类型随 BUILD_SHARED_LIBS 变化
   ```
2. `target_include_directories(... PUBLIC ...)` 让 `mathlib` 自己和使用它的 `demo_app` 都能找到 `include/`，不必在每个消费者里重复写路径；
3. 这里用的 `$<BUILD_INTERFACE:...>` 和 `$<INSTALL_INTERFACE:...>` 是**生成器表达式**：构建树里用源码目录的 include，安装后改用 `<prefix>/include`。第 10 篇会完整解释这套机制。

---

**静态库从源码到链接的流向**：

```mermaid
flowchart LR
    A["math.cpp"] --> B["编译"]
    B --> C["math.cpp.obj"]
    C --> D["归档 ar / lib"]
    D --> E["libmathlib.a 或 mathlib.lib"]
    F["main.cpp"] --> G["编译"]
    G --> H["main.cpp.obj"]
    H --> I["链接器"]
    E --> I
    I --> J["main.exe<br/>库代码被复制进可执行文件"]
```

## 三、构建与产物路径实测

```bash
cmake -S demo -B demo/build -G Ninja
cmake --build demo/build
```

本机实测输出：

```text
[1/6] Building CXX object mathlib/CMakeFiles/mathlib.dir/src/math.cpp.obj
[2/6] Building CXX object tests/CMakeFiles/test_math.dir/test_math.cpp.obj
[3/6] Linking CXX static library mathlib\libmathlib.a
[4/6] Building CXX object app/CMakeFiles/demo_app.dir/main.cpp.obj
[5/6] Linking CXX executable tests\test_math.exe
[6/6] Linking CXX executable app\demo_app.exe
```

可以看到静态库生成在 `demo/build/mathlib/libmathlib.a`（Windows MinGW 下静态库仍为 `.a` 命名，MSVC 下为 `mathlib.lib`）。

### 3.1 CMake 如何决定库放到哪

默认情况下，CMake 把目标产物放在**与声明它的 `CMakeLists.txt` 对应的构建子目录**中，所以 `mathlib/CMakeLists.txt` 声明的 `mathlib` 会落在 `build/mathlib/`。要自定义位置：

```cmake
set_target_properties(mathlib PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"   # 静态库 / 导入库
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"   # 动态库 .so / .dylib
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")  # 可执行文件 / DLL
```

或者在顶层统一设置变量 `CMAKE_ARCHIVE_OUTPUT_DIRECTORY` 等（第 04 篇已提）。

### 3.2 单配置 vs 多配置生成器的路径差异

| 生成器 | 典型构建类型 | 产物路径示例 |
| --- | --- | --- |
| Ninja / Unix Makefiles（单配置） | 由 `CMAKE_BUILD_TYPE` 决定，配置时固定 | `build/mathlib/libmathlib.a` |
| Visual Studio / Xcode（多配置） | 构建时通过 `--config Debug/Release` 选择 | `build/Debug/mathlib.lib`、`build/Release/mathlib.lib` |

这也是为什么写脚本找产物时，**不要硬编码 `build/Debug/...`**，而应该用 `$<TARGET_FILE:mathlib>` 这类生成器表达式，或者直接引用目标名让 CMake 自动解析。

---

## 四、源码树与构建树：别再把产物写进源码目录

| 概念 | 标志文件 | 说明 |
| --- | --- | --- |
| 源码树（Source Tree） | 顶层 `CMakeLists.txt` | 存放手写的代码与构建脚本，纳入 Git |
| 构建树（Build Tree） | `CMakeCache.txt` | 存放生成的构建文件与中间产物，**不要纳入 Git** |

`demo/` 的目录结构体现了一个干净的分层：

```text
demo/
├── CMakeLists.txt          # 顶层配置
├── mathlib/                # 库模块：自己的 CMakeLists.txt + include/ + src/
├── app/                    # 应用模块
├── tests/                  # 测试模块
├── cmake/                  # CMake 脚本与模板
├── scripts/                # 脚本模式用的 .cmake
└── build/                  # 构建树（生成物，gitignore）
    ├── mathlib/libmathlib.a
    ├── app/demo_app.exe
    └── tests/test_math.exe
```

推荐在 `.gitignore` 中忽略：

```gitignore
build/
cmake-build-*/
out/
install_out/
```

### 4.1 一个定位路径的经验法则

写 `CMakeLists.txt` 时经常需要引用路径，优先使用这些内置变量，而不是相对路径或硬编码绝对路径：

| 变量 | 含义 |
| --- | --- |
| `CMAKE_SOURCE_DIR` | 顶层源码目录 |
| `CMAKE_BINARY_DIR` | 顶层构建目录 |
| `CMAKE_CURRENT_SOURCE_DIR` | **当前正在处理的 `CMakeLists.txt` 所在源码目录** |
| `CMAKE_CURRENT_BINARY_DIR` | 当前 `CMakeLists.txt` 对应的构建目录 |

例如 `mathlib/CMakeLists.txt` 里写 `${CMAKE_CURRENT_SOURCE_DIR}/include`，指的是 `demo/mathlib/include`；如果误写成 `${CMAKE_SOURCE_DIR}/include`，就指向了不存在的 `demo/include`。第 09 篇会进一步对比 `PROJECT_*` 与 `CMAKE_*` 两组变量。

---

**源码树与构建树分离后的目录形态**：

```mermaid
flowchart TD
    A["项目根目录"] --> B["源码树（纳入 Git）"]
    A --> C["build/ 构建树（加入 .gitignore）"]
    B --> B1["CMakeLists.txt"]
    B --> B2["src/"]
    B --> B3["include/"]
    C --> C1["CMakeCache.txt"]
    C --> C2["build.ninja / Makefile"]
    C --> C3["CMakeFiles/"]
    C --> C4["可执行程序与库产物"]
```

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `fatal error: mathlib/math.h: No such file or directory` | 只在库内部用了 `PRIVATE` 包含头文件，没向消费者暴露 | 头文件目录用 `PUBLIC` 挂到库目标上 |
| 静态库链接报 `undefined reference` | 依赖的库顺序不对，或没写 `target_link_libraries` | 用目标依赖让 CMake 自动排序 |
| 修改了头文件路径但没生效 | `CMakeCache.txt` 缓存旧配置 | 重新 configure，必要时删 `build/` |
| 把 `build/` 提交到仓库 | `.gitignore` 没写 | 加上 `build/` 等忽略规则 |

---

## 下一篇

一个工程之所以能清晰扩展，靠的是 CMake 的三个核心概念：**目标（Target）、属性（Property）、API**。下一篇把它们和「属性传递机制」一起，建立现代 CMake 的完整心智模型。
