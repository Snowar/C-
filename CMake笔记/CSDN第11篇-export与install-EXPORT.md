# CMake 从零开始（十一）：`export` 与 `install(EXPORT)`

> 标签：`#CMake` `#C++` `#导出目标` `#现代CMake`
> 配套示例：`demo/install_out/lib/cmake/Demo/DemoTargets.cmake`

---

## 本篇目标

第 10 篇用 `install(EXPORT)` 把目标导出给下游。CMake 其实有两套导出命令：`export(TARGETS)` 导出**构建树**里的目标，`install(EXPORT)` 导出**安装树**里的目标。本篇讲清两者的差别和适用场景，并逐段读懂生成的 `DemoTargets.cmake`。

---

## 一、两种导出的定位

| 命令 | 导出位置 | 典型用途 | 生成的导入目标指向 |
| --- | --- | --- | --- |
| `export(TARGETS ... FILE xxx.cmake)` | 构建树（`build/`） | 不需要安装，直接让同机另一个构建目录使用当前构建产物；大型项目子构建互通 | `build/` 里的 `.a` / `.so` |
| `install(EXPORT <set> ...)` | 安装树（`<prefix>`） | **正式发布库给用户**，配合 `XXXConfig.cmake` 与 `find_package` | `<prefix>/lib/` 里的已安装库 |

### 1.1 `export(TARGETS)` 示例

在 `demo/CMakeLists.txt` 里可以额外加一句，用于「构建树直接消费」：

```cmake
export(TARGETS mathlib
    FILE "${CMAKE_CURRENT_BINARY_DIR}/DemoBuildTreeTargets.cmake"
    NAMESPACE DemoBuild::)
```

下游工程（不安装，直接引用构建树）：

```cmake
include("E:/.../demo/build/DemoBuildTreeTargets.cmake")
target_link_libraries(consumer PRIVATE DemoBuild::mathlib)
```

注意这里是用 `include()` 直接加载，而不是 `find_package()`，因为构建树里没有 Config 文件。

### 1.2 `install(EXPORT)` 示例

```cmake
install(TARGETS mathlib EXPORT DemoTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin)

install(EXPORT DemoTargets
    FILE DemoTargets.cmake
    NAMESPACE Demo::
    DESTINATION lib/cmake/Demo)
```

**关键点**：`install(TARGETS ... EXPORT <set>)` 和 `install(EXPORT <set>)` 必须通过同一个导出集名字 `<set>` 关联起来；没有加进任何 `EXPORT` 集合的目标不会出现在导出文件里。

---

**两种导出方式的定位与产物**：

```mermaid
flowchart LR
    A["export(TARGETS ... FILE ...)"] --> B["构建树导出文件"]
    B --> B1["供同机其他构建目录直接引用<br/>不依赖 install"]
    C["install(EXPORT ... DESTINATION ...)"] --> D["安装树导出文件"]
    D --> D1["随库一起发布<br/>供外部项目 find_package 使用"]
    D1 --> E["生成导入目标 Demo::mathlib"]
```

## 二、逐段读懂生成的 `DemoTargets.cmake`

`demo/install_out/lib/cmake/Demo/DemoTargets.cmake` 中真正重要的几段：

### 2.1 防重复导入

```cmake
foreach(_cmake_expected_target IN ITEMS Demo::demo_app Demo::mathlib)
  if(TARGET "${_cmake_expected_target}")
    list(APPEND _cmake_targets_defined "${_cmake_expected_target}")
  ...
endforeach()
if(_cmake_targets_defined STREQUAL _cmake_expected_targets)
  ...
  return()
endif()
```

同一个 `DemoTargets.cmake` 被多次 `include` 时不会重复定义导入目标（重复 `add_library(... IMPORTED)` 会直接报错），否则只定义了一部分则报致命错误。

### 2.2 反推安装前缀

```cmake
get_filename_component(_IMPORT_PREFIX "${CMAKE_CURRENT_LIST_FILE}" PATH)
get_filename_component(_IMPORT_PREFIX "${_IMPORT_PREFIX}" PATH)
get_filename_component(_IMPORT_PREFIX "${_IMPORT_PREFIX}" PATH)
get_filename_component(_IMPORT_PREFIX "${_IMPORT_PREFIX}" PATH)
```

连续向上取 4 级：从 `<prefix>/lib/cmake/Demo/DemoTargets.cmake` 反推出 `<prefix>`。**这也是为什么 `install(EXPORT)` 的 `DESTINATION` 建议用 `<lib>/cmake/<Package>` 这类层级固定的路径**——`configure_package_config_file()` 在展开 `@PACKAGE_INIT@` 时会按同样的层级计算 `PACKAGE_PREFIX_DIR`，两者必须一致，否则路径会错。

### 2.3 创建导入目标并写入接口属性

```cmake
add_executable(Demo::demo_app IMPORTED)
add_library(Demo::mathlib STATIC IMPORTED)

set_target_properties(Demo::mathlib PROPERTIES
  INTERFACE_COMPILE_FEATURES "cxx_std_17"
  INTERFACE_INCLUDE_DIRECTORIES "${_IMPORT_PREFIX}/include"
)
```

这几行正是 `$<INSTALL_INTERFACE:include>` 和 `target_compile_features(mathlib PUBLIC cxx_std_17)` 的落地结果。

### 2.4 多配置与文件存在性校验

```cmake
file(GLOB _cmake_config_files "${CMAKE_CURRENT_LIST_DIR}/DemoTargets-*.cmake")
foreach(_cmake_config_file IN LISTS _cmake_config_files)
  include("${_cmake_config_file}")
endforeach()
```

单配置生成器（Ninja/Make）会生成 `DemoTargets-noconfig.cmake`，里面写明 `IMPORTED_LOCATION` 指向 `libmathlib.a`；多配置生成器（VS）则生成 `DemoTargets-debug.cmake`、`DemoTargets-release.cmake`，按 `--config` 加载对应库。

末尾还有一段校验：如果导入目标引用的库文件不存在，会直接报 `FATAL_ERROR` 并列出可能原因（文件被删、安装不完整、包内容不全），这对排查「装了一半」特别友好。

---

## 三、`NAMESPACE` 与 `EXPORT_NAME`

### 3.1 `NAMESPACE`

`install(EXPORT ... NAMESPACE Demo::)` 给所有导出目标自动加前缀 `Demo::`。这是现代 CMake 强烈推荐的约定：

- 明确区分「外部导入目标」和「本项目内部目标」；
- 避免两个包都导出名为 `mathlib` 的目标导致冲突；
- 一眼看出依赖来自哪个包：`Qt6::Widgets`、`fmt::fmt`、`Demo::mathlib`。

### 3.2 `EXPORT_NAME`

如果在导出集合里想让目标换一个名字：

```cmake
set_target_properties(mathlib PROPERTIES EXPORT_NAME core)
# 配合 NAMESPACE Demo::，下游看到的是 Demo::core
```

而 `OUTPUT_NAME` 改的是**生成的文件名**（比如把 `libmathlib.a` 改成 `libdemo_core.a`），两者互不影响：

| 属性 | 影响什么 |
| --- | --- |
| `OUTPUT_NAME` | 磁盘上产物的文件名 |
| `EXPORT_NAME` | 导出给下游的目标名 |
| `NAMESPACE`（`install(EXPORT)` 参数） | 导出目标名的统一前缀 |

---

**DemoTargets.cmake 被消费方加载时发生的事**：

```mermaid
flowchart TD
    A["find_package Demo CONFIG"] --> B["加载 DemoConfig.cmake"]
    B --> C["include DemoTargets.cmake"]
    C --> D{"导入目标已存在?"}
    D -->|"是"| E["跳过，避免重复定义"]
    D -->|"否"| F["反推 _IMPORT_PREFIX"]
    F --> G["校验库文件是否存在"]
    G --> H["add_library Demo::mathlib IMPORTED"]
    H --> I["写入 INTERFACE_INCLUDE_DIRECTORIES 与 IMPORTED_LOCATION"]
```

## 四、一个容易忽略的限制

**同一个目标不能出现在两个不同的 `EXPORT` 集合中**。例如：

```cmake
# 错误：mathlib 同时属于 FooTargets 和 BarTargets
install(TARGETS mathlib EXPORT FooTargets ARCHIVE DESTINATION lib)
install(TARGETS mathlib EXPORT BarTargets ARCHIVE DESTINATION lib)
```

配置会直接报错。解决方式是把相关目标放进同一个导出集合，或用 `install(TARGETS ... EXPORT)` 为不同用途分别定义清晰的目标分组（不重叠）。

此外，导出目标依赖的其他目标也必须在导出集合中；如果 `libA` 的 `PUBLIC` 链接依赖 `libB`，那么 `libB` 也要一起导出，否则下游加载 `libA` 时会遇到未定义的 `Demo::libB`。

---

## 五、调试技巧

```bash
# 查看安装导出的目标定义
grep -n "add_library\|INTERFACE_" demo/install_out/lib/cmake/Demo/DemoTargets.cmake

# 查看具体库文件路径（单配置）
cat demo/install_out/lib/cmake/Demo/DemoTargets-noconfig.cmake
```

当下游报 `The imported target "..." references the file ... but this file does not exist` 时，对照这两份文件能立刻定位是「安装漏了库文件」还是「`DESTINATION` 层级与 `@PACKAGE_INIT@` 不匹配」。

---

## 下一篇

导出与导入解决了「怎么找到库」。接下来处理另一类高频问题：静态库与动态库在生成和使用上到底差在哪，以及 Linux 下运行时找不到 `.so` 的 rpath 机制。
