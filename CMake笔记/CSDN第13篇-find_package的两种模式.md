# CMake 从零开始（十三）：`find_package` 的 Module 模式与 Config 模式

> 标签：`#CMake` `#C++` `#find_package` `#依赖管理`

---

## 本篇目标

`find_package` 是 CMake 接入第三方依赖的总入口，但它的行为因「Module 模式」和「Config 模式」而完全不同。搞清楚这两种模式的关系，才能明白为什么有的库装完直接 `find_package(XXX CONFIG)` 就能用，有的却要自己写 `FindXXX.cmake`。

---

## 一、完整语法

```cmake
find_package(<PackageName> [version] [EXACT] [QUIET] [MODULE] [CONFIG]
             [REQUIRED] [COMPONENTS <comp>...]
             [OPTIONAL_COMPONENTS <comp>...]
             [NO_POLICY_SCOPE])
```

常用组合：

```cmake
find_package(Demo 1.2 CONFIG REQUIRED)              # 强制 Config 模式
find_package(Threads REQUIRED)                      # 自动选择模式
find_package(Qt6 REQUIRED COMPONENTS Widgets Core)  # 组件化查找
find_package(PkgConfig REQUIRED)                    # 查找内置模块
```

| 参数 | 含义 |
| --- | --- |
| `version` / `EXACT` | 版本要求，`EXACT` 要求精确匹配 |
| `REQUIRED` | 找不到直接报 FATAL_ERROR 停止配置 |
| `QUIET` | 找到时不打印提示信息 |
| `MODULE` | 强制只用 Module 模式 |
| `CONFIG` | 强制只用 Config 模式 |
| `COMPONENTS` | 要求包内特定组件，如 Qt6 的 `Widgets` |
| `OPTIONAL_COMPONENTS` | 组件可选，找不到不报错 |

---

## 二、两种模式的本质区别

### 2.1 Module 模式：查找脚本由「使用方」提供

CMake 寻找名为 `Find<PackageName>.cmake` 的脚本并执行它，由这个脚本用 `find_path`、`find_library`、`find_file` 等命令拼出结果变量：

```cmake
# 典型 FindXXX.cmake 内部逻辑
find_path(XXX_INCLUDE_DIR xxx.h PATHS ...)
find_library(XXX_LIBRARY NAMES xxx PATHS ...)
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(XXX REQUIRED_VARS XXX_LIBRARY XXX_INCLUDE_DIR)

if(XXX_FOUND AND NOT TARGET XXX::XXX)
    add_library(XXX::XXX UNKNOWN IMPORTED)
    set_target_properties(XXX::XXX PROPERTIES
        IMPORTED_LOCATION "${XXX_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${XXX_INCLUDE_DIR}")
endif()
```

特点：

- 脚本来自 CMake 内置 `Modules/` 目录，或项目自己放在 `CMAKE_MODULE_PATH` 下；
- 传统输出是 `<Pkg>_FOUND`、`<Pkg>_INCLUDE_DIRS`、`<Pkg>_LIBRARIES` 等变量（现代写法也会顺手创建导入目标）；
- 适用于**没有提供 CMake 配置文件**的老库、系统库（如 `Threads`、`PkgConfig`）。

### 2.2 Config 模式：配置文件由「库提供方」随安装一起提供

CMake 寻找 `<PackageName>Config.cmake` 或 `<packagename>-config.cmake`（以及同名 `Version.cmake`），这些文件由库自己安装——也就是第 10、11 篇里 `DemoConfig.cmake` + `DemoTargets.cmake` 那一套。

特点：

- 库作者最清楚自己的头文件位置、依赖哪些其他库、有哪些组件，因此由他来定义导入目标最准确；
- 下游通常只需 `find_package(Demo CONFIG REQUIRED)` + `target_link_libraries(app PRIVATE Demo::mathlib)`；
- **现代 CMake 强烈推荐的方式**，也是 Qt6、fmt、spdlog、Catch2 等主流库的通行做法。

### 2.3 对比表

| 维度 | Module 模式 | Config 模式 |
| --- | --- | --- |
| 查找文件 | `Find<Name>.cmake` | `<Name>Config.cmake` / `<name>-config.cmake` |
| 谁提供 | CMake 官方或**使用方** | **库提供方**（随库安装） |
| 主要产物 | 变量（现代也会建导入目标） | 导入目标（如 `Demo::mathlib`） |
| 依赖信息准确性 | 依赖使用方手写维护，容易过时 | 库方随版本同步维护 |
| 推荐程度 | 兼容老库时不得不用 | **新项目/新库首选** |

---

**`find_package` 的模式选择决策树**：

```mermaid
flowchart TD
    A["find_package 包名"] --> B{"指定了 CONFIG / MODULE ?"}
    B -->|"CONFIG"| E["Config 模式"]
    B -->|"MODULE"| C["Module 模式"]
    B -->|"未指定"| D{"CMAKE_MODULE_PATH 或内置<br/>存在 Find包名.cmake ?"}
    D -->|"是"| C
    D -->|"否"| E
    C --> C1["执行 Find脚本，产出变量与导入目标"]
    E --> E1["搜索 包名Config.cmake / 包名-config.cmake"]
    E1 --> F{"找到?"}
    F -->|"是"| G["加载配置与导入目标"]
    F -->|"否"| H["REQUIRED 时报错终止"]
```

## 三、查找顺序与搜索路径

从 CMake 3.3 起，不带 `MODULE`/`CONFIG` 时**先尝试 Config 模式，再尝试 Module 模式**；若设置 `CMAKE_FIND_PACKAGE_PREFER_CONFIG=ON` 也会优先 Config。

Config 模式的主要搜索路径包括：

1. `<PackageName>_DIR`（最直接，跳过搜索）；
2. `CMAKE_PREFIX_PATH` 列表中的每个 `<prefix>/lib/cmake/<Name>/` 等位置；
3. `CMAKE_FRAMEWORK_PATH`、`CMAKE_APPBUNDLE_PATH`；
4. 系统路径（`/usr`、`/usr/local`、`C:/Program Files` 等）与 PATH 中的前缀。

Module 模式则先搜 `CMAKE_MODULE_PATH`，再搜 CMake 安装目录下的 `Modules/`。

### 3.1 本机实测

`consumer` 配置时传了 `CMAKE_PREFIX_PATH`：

```bash
cmake -S consumer -B consumer/build -G Ninja \
      -DCMAKE_PREFIX_PATH="E:/.../demo/install_out"
```

CMake 找到 `<prefix>/lib/cmake/Demo/DemoConfig.cmake`，执行其中的 `include("${CMAKE_CURRENT_LIST_DIR}/DemoTargets.cmake")`，于是创建了 `Demo::mathlib` 导入目标。整个查找链：

```text
-DCMAKE_PREFIX_PATH=<prefix>
   → <prefix>/lib/cmake/Demo/DemoConfig.cmake
   → DemoConfigVersion.cmake 校验版本（1.2 <= 1.2.3，SameMajorVersion 通过）
   → DemoConfig.cmake 展开 @PACKAGE_INIT@，计算 PACKAGE_PREFIX_DIR
   → include(DemoTargets.cmake) 创建 Demo::mathlib 等导入目标
   → target_link_libraries(consumer PRIVATE Demo::mathlib) 生效
```

也可以跳过搜索，直接指定 Config 所在目录：

```bash
cmake -S consumer -B consumer/build -G Ninja \
      -DDemo_DIR="E:/.../demo/install_out/lib/cmake/Demo"
```

---

## 四、版本文件是怎么工作的

`write_basic_package_version_file(... COMPATIBILITY SameMajorVersion)` 生成的 `DemoConfigVersion.cmake` 负责版本匹配：

| COMPATIBILITY | 规则 |
| --- | --- |
| `AnyNewerVersion` | 安装版本 ≥ 请求版本即可 |
| `SameMajorVersion` | 主版本相同且安装版本 ≥ 请求版本（语义化版本常用） |
| `SameMinorVersion` | 主、次版本都相同 |
| `ExactVersion` | 精确相等（配合 `find_package(... EXACT)`） |
| `UnixExactVersion` / `UnixSameMajorVersion` | Linux 发行版风格（额外忽略补丁号等细节） |

---

## 五、常用辅助模块

### 5.1 `PkgConfig`：接入只提供 `.pc` 文件的 C 库

很多 C 库（如 libcurl、jsoncpp 的某些安装方式）只提供 pkg-config 的 `.pc` 文件：

```cmake
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCURL REQUIRED IMPORTED_TARGET libcurl)
target_link_libraries(app PRIVATE PkgConfig::LIBCURL)
```

`IMPORTED_TARGET` 会创建 `PkgConfig::LIBCURL` 导入目标，比直接拼 `${LIBCURL_LIBRARIES}` 更符合现代 CMake 风格。若库装在非标准目录，配置时设置 `PKG_CONFIG_PATH`。

### 5.2 `FetchContent`：没有预装包时直接拉源码

```cmake
include(FetchContent)
FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG        10.2.1
)
FetchContent_MakeAvailable(fmt)

target_link_libraries(app PRIVATE fmt::fmt)
```

它会把依赖作为当前构建的一部分编译，适合「怕用户机器缺依赖」的场景；正式发布系统包时则仍推荐 `find_package` + 包管理器（vcpkg / Conan / apt）。

---

**依赖来源的三种接入路径**：

```mermaid
flowchart LR
    A["系统已安装且提供 Config"] --> B["find_package CONFIG"]
    C["老库无 Config 文件"] --> D["find_package MODULE<br/>或 PkgConfig"]
    E["没有预装包"] --> F["FetchContent 拉源码<br/>add_subdirectory 并入构建"]
    B --> G["导入目标"]
    D --> G
    F --> G
```

## 六、排查 `find_package` 找不到包的正确姿势

```bash
# CMake 3.17+：打印完整的查找过程，列出它尝试过的每一个路径
cmake -S . -B build --debug-find

# 或配置时打开查找日志变量
cmake -S . -B build -DCMAKE_FIND_DEBUG_MODE=ON
```

按这个顺序检查：

1. 包是否真的装了，`<Name>Config.cmake` 在哪个目录；
2. `CMAKE_PREFIX_PATH` 或 `<Name>_DIR` 是否指向该目录的上级/Config 目录；
3. 版本要求是否被 `DemoConfigVersion.cmake` 拒绝（把 `REQUIRED` 去掉再看提示）；
4. 使用的是 Config 还是 Module 模式（不确定就显式写 `CONFIG`）。

---

## 七、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `Could not find a package configuration file` | 搜索路径不对，或库没装开发包（如只装 runtime 没装 `-dev`） | 用 `--debug-find` 看尝试路径，设 `CMAKE_PREFIX_PATH` / `<Name>_DIR` |
| 找到了包但 `TARGET Demo::mathlib` 不存在 | Config 文件没 `include(XXXTargets.cmake)` | 修库方的 Config 模板 |
| 版本明明够却报不兼容 | 主版本不同且用了 `SameMajorVersion` | 调整版本要求或兼容策略 |
| `find_package` 把系统里另一个同名库找出来了 | PATH / 系统路径中存在同名包 | 用 `<Name>_DIR` 精确定位 |

---

## 下一篇

从下一篇开始进入 CMake 脚本语法：先把 `message` 和三种变量（普通变量、缓存变量、环境变量）以及作用域彻底理顺，为读懂真实开源工程的 `CMakeLists.txt` 打基础。
