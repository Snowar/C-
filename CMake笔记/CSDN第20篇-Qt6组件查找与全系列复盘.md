# CMake 从零开始（二十）：Qt6 组件查找与全系列排错复盘

> 标签：`#CMake` `#Qt6` `#C++` `#总结`

---

## 本篇目标

用 Qt6 这个「多组件 + 自带代码生成工具」的典型库收尾：看懂 `find_package(Qt6 REQUIRED COMPONENTS Widgets)` 背后的组件查找机制，再给整个系列做一份可直接查阅的排错清单。

---

## 一、最小 Qt6 + CMake 工程

本机环境：MSYS2 MinGW64、Qt 6.12.1、CMake 4.5.2 + Ninja。

```cmake
cmake_minimum_required(VERSION 3.18)
project(Qt6Demo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_add_executable(qt6_demo main.cpp)
target_link_libraries(qt6_demo PRIVATE Qt6::Widgets)
```

```cpp
#include <QApplication>
#include <QLabel>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QLabel label("Hello, Qt6 with CMake!");
    label.show();
    return app.exec();
}
```

配置、构建、运行：

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/qt6_demo.exe
```

本机实测配置通过，构建产出 `qt6_demo.exe`。

---

## 二、`COMPONENTS` 到底查了什么

`find_package(Qt6 REQUIRED COMPONENTS Widgets)` 不是一次查找，而是**先找主包，再逐个找组件包**：

```text
-- Qt6_VERSION=6.12.1
-- Qt6_DIR=C:/Users/dream/msys64/mingw64/lib/cmake/Qt6
-- Qt6Widgets_DIR=C:/Users/dream/msys64/mingw64/lib/cmake/Qt6Widgets
-- Qt6Widgets_FOUND=1
```

查找顺序：

1. 找到 `Qt6Config.cmake`（主包入口，提供 Qt6 版本、工具链、公共宏）；
2. 对每个组件找 `Qt6<Component>Config.cmake`，如 `Qt6WidgetsConfig.cmake`；
3. 组件配置脚本检查依赖组件（Widgets 依赖 Gui、Core），递归加载；
4. 定义导入目标 `Qt6::Widgets`、`Qt6::Gui`、`Qt6::Core`；
5. `REQUIRED` 表示任一组件缺失即配置失败；`OPTIONAL_COMPONENTS` 则允许缺失并用 `Qt6<Comp>_FOUND` 判断。

```cmake
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(Qt6 OPTIONAL_COMPONENTS Multimedia)

if(Qt6Multimedia_FOUND)
    target_link_libraries(qt6_demo PRIVATE Qt6::Multimedia)
endif()
```

**Qt6 组件查找的递归过程**：

```mermaid
flowchart TD
    A["find_package Qt6 REQUIRED COMPONENTS Widgets"] --> B["定位 Qt6Config.cmake"]
    B --> C["读取 Qt6_VERSION 与公共宏"]
    C --> D["定位 Qt6WidgetsConfig.cmake"]
    D --> E{"依赖组件已加载?"}
    E -->|"否"| F["递归加载 Qt6Gui / Qt6Core"]
    E -->|"是"| G["创建导入目标 Qt6::Widgets"]
    F --> G
    G --> H["target_link_libraries PRIVATE Qt6::Widgets"]
    H --> I["自动带上 -I、编译宏与传递依赖"]
```

---

## 三、`qt_add_executable` 与普通 `add_executable`

Qt 自带 `qt_add_executable`（Qt 6 推荐），相比普通 `add_executable` 多做几件事：

| 能力 | 说明 |
| --- | --- |
| 自动处理 `AUTOMOC` / `AUTOUIC` / `AUTORCC` | 含 `Q_OBJECT` 的头文件自动生成 moc 源文件 |
| 平台 bundle 配置 | macOS 生成 `.app`、Windows 可配置 GUI 子系统避免弹控制台 |
| 与 Qt 部署工具衔接 | 方便 `qt_generate_deploy_app_script` 收集运行期插件与 DLL |

简单工程用 `add_executable` 也可以，但要自己开 `set(CMAKE_AUTOMOC ON)`；涉及 `Q_OBJECT` 时推荐直接用 `qt_add_executable`。

另外提醒：Qt6 是 MinGW ABI 时，整个工程必须统一用 MinGW 工具链；如果 CMake 选到了 MSVC，会出现「Config 能找到但链接报 unresolved external」这类 ABI 不匹配错误。配置时可用 `-DCMAKE_PREFIX_PATH` 明确指向 Qt6 前缀（本机为 `C:/Users/dream/msys64/mingw64`）。

---

## 四、全系列排错决策树

遇到 CMake 问题时，按这个顺序排查最快：

```mermaid
flowchart TD
    A["CMake 出问题"] --> B{"配置阶段就失败?"}
    B -->|"是"| C["看 CMakeCache.txt 与首条 Error"]
    C --> C1["找不到编译器 → 检查生成器与 PATH"]
    C --> C2["find_package 失败 → CMAKE_FIND_DEBUG_MODE=ON"]
    C --> C3["策略报错 → 检查 cmake_minimum_required"]
    B -->|"否"| D{"编译或链接失败?"}
    D -->|"是"| E["查 compile_commands.json 里的 -I 与 -D"]
    E --> E1["头文件找不到 → 检查 PUBLIC/INSTALL_INTERFACE"]
    E --> E2["符号未定义 → 检查链接依赖与 ABI 是否混用"]
    D -->|"否"| F{"运行时报错?"}
    F -->|"是"| G["动态库找不到 → 检查 rpath / PATH"]
    F -->|"否"| H["运行 ctest / 检查 install_manifest.txt"]
```

四个最有用的调试手段：

```bash
# 1. 打印完整查找过程（CMake 3.17+）
cmake -S . -B build --debug-find

# 2. 查看每个源文件真实的编译命令
cat build/compile_commands.json

# 3. 打印详细构建命令
cmake --build build --verbose     # 或 ninja -v / make VERBOSE=1

# 4. 打印目标属性（在 CMakeLists.txt 中临时加入）
get_target_property(_inc mathlib INTERFACE_INCLUDE_DIRECTORIES)
message(STATUS "mathlib inc = ${_inc}")
```

---

## 五、20 篇全系列索引

| 篇 | 主题 | 核心命令 / 概念 |
| --- | --- | --- |
| 01 | 为什么需要 CMake、安装、三大工具、Hello World | `cmake` / `cmake --build` / `ctest` / `cpack` |
| 02 | CTest、install、CPack、脚本模式 | `add_test` / `install()` / `cmake -P` / `cmake -E` |
| 03 | `cmake_minimum_required` 与 `project` | policy、编译器探测、版本变量 |
| 04 | `include`、`install`、`add_executable` | 配置期 vs 安装期 |
| 05 | 静态库与构建目录 | `add_library STATIC`、源码树 / 构建树 |
| 06 | 现代 CMake 三大核心 | 目标、属性、API |
| 07 | `target_include_directories` 与 `target_link_libraries` | `PUBLIC` / `PRIVATE` / `INTERFACE` |
| 08 | 属性传递机制 | `INTERFACE_*` 递归展开 |
| 09 | `add_subdirectory` 与库输出路径 | `CMAKE_*_OUTPUT_DIRECTORY`、路径变量 |
| 10 | 基于目标的库发布与使用 | 安装 + Config + 消费方 `find_package` |
| 11 | `export` 与 `install(EXPORT)` | `NAMESPACE`、`DemoTargets.cmake` |
| 12 | 静态库 / 动态库与 rpath | `BUILD_SHARED_LIBS`、`$ORIGIN` |
| 13 | `find_package` 的两种模式 | Module vs Config、`CMAKE_PREFIX_PATH` |
| 14 | `message` 与三种变量、作用域 | 普通 / 缓存 / 环境变量、`PARENT_SCOPE` |
| 15 | `if` 表达式与变量引用 | 真值表、`CMP0054` |
| 16 | `foreach`、`while` 与函数 | `cmake_parse_arguments`、function vs macro |
| 17 | 开源工程的环境检测与条件编译 | `Check*` 模块、`try_compile`、`configure_file` |
| 18 | pkg-config 与 jsoncpp 实战 | `pkg_check_modules IMPORTED_TARGET` |
| 19 | libcurl 式开源库构建与导出 | `option()`、构建树 / 安装树导出、生成器表达式 |
| 20 | Qt6 组件查找与全系列复盘 | `COMPONENTS`、`qt_add_executable`、排错清单 |

---

## 六、写在最后：现代 CMake 的三条心法

1. **面向目标编程**：能用 `target_*` 就不用全局 `include_directories` / `link_libraries`；
2. **显式声明依赖方向**：`PRIVATE` 封装实现、`PUBLIC` 暴露给直接依赖方、`INTERFACE` 只给下游；
3. **让库自己描述自己**：提供方用 `install(EXPORT)` + Config 文件发布导入目标，消费方一行 `find_package` + `target_link_libraries` 收尾。

把这三件事吃透，读绝大多数 C++ 开源项目的构建脚本都不再发怵。
