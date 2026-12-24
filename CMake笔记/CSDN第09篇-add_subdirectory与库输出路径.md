# CMake 从零开始（九）：`add_subdirectory` 与静态库输出路径定位

> 标签：`#CMake` `#C++` `#多目录工程`
> 配套示例：`demo/`（`mathlib/`、`app/`、`tests/` 三个子目录）

---

## 本篇目标

单目录工程撑不过三个模块。本篇讲清 `add_subdirectory()` 如何组织多目录工程、子目录的变量作用域，以及 CMake 到底凭什么把 `libmathlib.a` 放到 `build/mathlib/` 而不是别处。

---

## 一、`add_subdirectory` 基本用法

```cmake
add_subdirectory(source_dir [binary_dir] [EXCLUDE_FROM_ALL])
```

`demo/CMakeLists.txt`：

```cmake
add_subdirectory(mathlib)
add_subdirectory(app)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
```

它的行为：

1. 进入 `source_dir` 执行其中的 `CMakeLists.txt`；
2. 默认在构建树中创建同名的 `binary_dir`（即 `build/mathlib/`），子目录内生成的所有构建文件、目标产物默认落在这里；
3. 子目录里定义的目标（如 `mathlib`、`demo_app`）是**全局可见的**，父目录与兄弟目录都能直接用 `target_link_libraries(demo_app PRIVATE mathlib)` 引用；
4. 子目录里设置的普通变量默认**只在当前目录及更深的子目录可见**，不会反向影响父目录（要传出去需加 `PARENT_SCOPE`，第 14 篇详述）。

`EXCLUDE_FROM_ALL` 的作用：默认构建时不构建这个子目录里的目标，常用于 `examples/`、`benchmarks/`：

```cmake
add_subdirectory(examples EXCLUDE_FROM_ALL)
```

### 1.1 显式指定 binary_dir

```cmake
add_subdirectory(third_party/fmt "${CMAKE_BINARY_DIR}/_deps/fmt-build")
```

不常写，但在定制化构建目录布局或接入某些第三方库时有用。

---

## 二、路径变量：最容易混的四组

| 变量 | 含义 | 在 `demo/mathlib/CMakeLists.txt` 中的值 |
| --- | --- | --- |
| `CMAKE_SOURCE_DIR` | 顶层源码目录 | `.../demo` |
| `CMAKE_BINARY_DIR` | 顶层构建目录 | `.../demo/build` |
| `CMAKE_CURRENT_SOURCE_DIR` | 当前 `CMakeLists.txt` 所在源码目录 | `.../demo/mathlib` |
| `CMAKE_CURRENT_BINARY_DIR` | 当前 `CMakeLists.txt` 对应构建目录 | `.../demo/build/mathlib` |

再对比 `PROJECT_*` 一组：

| 变量 | 含义 |
| --- | --- |
| `PROJECT_SOURCE_DIR` | **最近一次 `project()` 调用所在源码目录** |
| `PROJECT_BINARY_DIR` | 最近一次 `project()` 调用对应构建目录 |
| `CMAKE_PROJECT_NAME` / `CMAKE_PROJECT_VERSION` | 始终指顶层工程 |

在只有一个 `project()` 的工程里，`PROJECT_SOURCE_DIR == CMAKE_SOURCE_DIR`；但如果引入的子项目自己调用了 `project()`，两者就会分叉。所以：

- 引用**当前模块**自己的文件：用 `CMAKE_CURRENT_SOURCE_DIR`；
- 引用**顶层工程**的路径：用 `CMAKE_SOURCE_DIR` 或显式传入的变量；
- 写可复用的子模块时，尽量别假设 `CMAKE_SOURCE_DIR` 就是自己，用 `CMAKE_CURRENT_SOURCE_DIR` 才安全。

---

**源码目录与二进制目录的对应关系**：

```mermaid
flowchart TD
    R["顶层源码目录<br/>CMAKE_SOURCE_DIR"] --> S1["mathlib/ 源码"]
    R --> S2["app/ 源码"]
    R --> S3["tests/ 源码"]
    R -->|"add_subdirectory 映射"| B["顶层构建目录<br/>CMAKE_BINARY_DIR"]
    B --> B1["mathlib/ 中间文件"]
    B --> B2["app/ 中间文件"]
    B --> B3["tests/ 中间文件"]
    B1 --> O["统一输出目录<br/>CMAKE_LIBRARY_OUTPUT_DIRECTORY"]
    B2 --> E["统一输出目录<br/>CMAKE_RUNTIME_OUTPUT_DIRECTORY"]
```

## 三、静态库输出路径是怎么定位的

实测 `demo` 的构建输出：

```text
[3/6] Linking CXX static library mathlib\libmathlib.a
[5/6] Linking CXX executable tests\test_math.exe
[6/6] Linking CXX executable app\demo_app.exe
```

CMake 的默认规则是：**每个目标的产物放在声明它的那个 `CMakeLists.txt` 对应的构建子目录**。所以：

| 目标 | 声明位置 | 默认产物路径 |
| --- | --- | --- |
| `mathlib` | `demo/mathlib/CMakeLists.txt` | `build/mathlib/libmathlib.a` |
| `demo_app` | `demo/app/CMakeLists.txt` | `build/app/demo_app.exe` |
| `test_math` | `demo/tests/CMakeLists.txt` | `build/tests/test_math.exe` |

这就是「构建目录结构与源码目录结构镜像对应」的原则，也是第 05 篇提到 `ARCHIVE_OUTPUT_DIRECTORY` 等变量之前默认行为的来源。

### 3.1 统一输出目录的两种粒度

**目录级**（在顶层设置，对当前目录及所有子目录生效，除非子目录覆盖）：

```cmake
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
```

设置后产物会集中到：

```text
build/lib/libmathlib.a
build/bin/demo_app.exe
build/bin/test_math.exe
```

**目标级**（只改某一个目标）：

```cmake
set_target_properties(mathlib PROPERTIES
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
```

### 3.2 多配置生成器的额外一层

Visual Studio / Xcode 下，CMake 会在输出目录后自动追加配置名：

```text
build/bin/Debug/demo_app.exe
build/bin/Release/demo_app.exe
```

如果想完全自定义，可以用生成器表达式：

```cmake
set_target_properties(demo_app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
```

### 3.3 不要硬编码产物路径

在构建脚本里需要引用目标产物时，优先用生成器表达式而不是猜路径：

| 表达式 | 含义 |
| --- | --- |
| `$<TARGET_FILE:mathlib>` | 目标产物的完整绝对路径 |
| `$<TARGET_FILE_NAME:mathlib>` | 仅文件名（如 `libmathlib.a`） |
| `$<TARGET_FILE_DIR:demo_app>` | 产物所在目录 |
| `$<TARGET_LINKER_FILE:mathlib>` | 链接时使用的库文件（DLL 场景下指向 `.lib` 导入库） |

例如给测试传参或写安装后脚本时：

```cmake
add_test(NAME math_add COMMAND test_math)
# 若需要把库路径作为参数传入：
# set_tests_properties(math_add PROPERTIES ENVIRONMENT "LIB_DIR=$<TARGET_FILE_DIR:mathlib>")
```

---

## 四、推荐的多目录工程模板

```text
MyProject/
├── CMakeLists.txt              # 顶层：project、全局选项、add_subdirectory、install、CPack
├── cmake/                      # 查找模块、Config 模板、公共脚本
├── include/MyProject/          # 若作为单一库发布时的公共头文件
├── src/                        # 主库源码
├── modules/
│   ├── core/                   # 子模块，各自带 CMakeLists.txt
│   └── net/
├── app/                        # 可执行程序
├── tests/                      # 单元测试
├── examples/                   # EXCLUDE_FROM_ALL
└── build/                      # 构建树（gitignore）
```

顶层只做「编排」，每个模块自己声明 `add_library` / `target_*`，依赖通过目标名连接。这样加一个模块只需在顶层多一行 `add_subdirectory`，不会把顶层 `CMakeLists.txt` 撑成千行巨石。

---

**推荐的多目录工程骨架**：

```mermaid
flowchart TD
    A["项目根 CMakeLists.txt<br/>project + add_subdirectory + enable_testing"] --> B["mathlib/<br/>add_library + target_include_directories PUBLIC"]
    A --> C["app/<br/>add_executable + target_link_libraries PRIVATE mathlib"]
    A --> D["tests/<br/>add_test + target_link_libraries PRIVATE mathlib"]
    B --> E["产出可复用库目标"]
    E --> C
    E --> D
```

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 子目录里找不到顶层头文件 | 误用 `CMAKE_CURRENT_SOURCE_DIR` 引用顶层路径 | 顶层路径用 `CMAKE_SOURCE_DIR` 或从顶层传入变量 |
| 子目录设置的变量父目录读不到 | 目录作用域隔离 | 用 `set(VAR val PARENT_SCOPE)` 或改用缓存变量/目标属性 |
| 改了子目录 `CMakeLists.txt` 但没重新构建 | 未重新 configure | 重跑 `cmake --build`（构建系统通常能自动检测并重配），必要时手动 configure |
| 兄弟目录之间链接报 `cannot find -lxxx` | 目标名拼错，或带 `::` 的导入目标尚未定义 | 先 `find_package` 再引用 `::` 目标；建议按依赖顺序 `add_subdirectory`，先声明库再声明消费者 |

---

## 下一篇

模块拆清楚之后，下一阶段是「把自己的库发布出去给别人用」。下一篇从完整链路讲起：安装头文件与库、导出目标、生成 Config 文件、下游 `find_package(CONFIG)`。
