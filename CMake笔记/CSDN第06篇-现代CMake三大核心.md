# CMake 从零开始（六）：现代 CMake 三大核心——目标、属性、API

> 标签：`#CMake` `#C++` `#现代CMake` `#工程化`

---

## 本篇目标

前面几篇已经写了不少 `add_executable`、`add_library`、`target_*`。从这一篇开始，把零散命令收束成一个统一的模型：**目标（Target）+ 属性（Property）+ API + 属性传递机制**。搞懂它，后面所有命令都能自己推出来，而不是死记硬背。

---

## 一、用面向对象来理解 CMake

现代 CMake 与老式 CMake 最大的差别，是「以目标为中心」还是「以全局变量为中心」。可以做一个很贴切的类比：

| 面向对象 | 现代 CMake | 例子 |
| --- | --- | --- |
| 类（Class） | **目标（Target）** | `add_library(mathlib ...)`、`add_executable(demo_app ...)` |
| 成员属性 | **属性（Property）** | `INTERFACE_INCLUDE_DIRECTORIES`、`LINK_LIBRARIES`、`CXX_STANDARD` |
| 成员函数 / 方法 | **API（命令）** | `target_include_directories`、`target_link_libraries`、`set_target_properties` |

老式写法用全局命令影响之后所有目标：

```cmake
# 不推荐：全局污染，后续所有目标都受影响
include_directories(${CMAKE_SOURCE_DIR}/include)
link_directories(${CMAKE_SOURCE_DIR}/lib)
add_definitions(-DENABLE_LOG)
add_executable(app1 a.cpp)
add_executable(app2 b.cpp)   # app2 被迫继承了上面所有设置
```

现代写法把配置挂在具体目标上：

```cmake
# 推荐：每个目标声明自己需要什么
add_executable(app1 a.cpp)
target_include_directories(app1 PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(app1 PRIVATE ENABLE_LOG=1)

add_executable(app2 b.cpp)
```

**目标 + 属性 + API + 属性传递机制 = 现代 CMake 构建系统的核心**。后面的 `PUBLIC/PRIVATE/INTERFACE`、`install(EXPORT)`、`find_package` 导出导入目标，全都是这套模型的延伸。

---

## 二、目标（Target）的完整分类

CMake 里的目标分为「二进制目标」「伪目标（非构建产物）」「导入目标」几大类：

### 2.1 二进制目标（由 `add_executable` / `add_library` 创建）

| 类型 | 创建方式 | 产物 |
| --- | --- | --- |
| Executable | `add_executable` | 可执行程序 |
| STATIC 库 | `add_library(foo STATIC ...)` | `.a` / `.lib` |
| SHARED 库 | `add_library(foo SHARED ...)` | `.so` / `.dll` / `.dylib` |
| MODULE 库 | `add_library(foo MODULE ...)` | 插件式动态库，不参与链接，运行时 `dlopen` 加载 |
| OBJECT 库 | `add_library(foo OBJECT ...)` | 只编译出 `.o`，不打包成库，可被其他目标直接引用其对象文件 |
| FRAMEWORK | `add_library(foo FRAMEWORK ...)` | macOS/iOS 的 `.framework` |

### 2.2 特殊/伪目标

| 类型 | 用途 |
| --- | --- |
| INTERFACE 库 | 不产出编译产物，只用来传递头文件路径、宏、链接依赖（pure header 库、聚合依赖常用） |
| IMPORTED 库 | 表示「构建树之外已存在的库」，由 `add_library(foo IMPORTED)` 或 `find_package` 创建，第 10、13 篇详述 |
| ALIAS 库 | 为已有目标创建只读别名 `add_library(foo::bar ALIAS foo)`，常用于给导出目标加命名空间风格的名字 |

### 2.3 库类型一览（`add_library` 支持的关键字）

```text
add_library(<name> [STATIC | SHARED | MODULE | OBJECT | INTERFACE] [EXCLUDE_FROM_ALL] sources...)
```

再加上 `IMPORTED` / `ALIAS` / `GLOBAL` 三种修饰形式，基本覆盖了 CMake 中所有的库形态。

其中 **INTERFACE 库**很值得单独记一笔：

```cmake
add_library(my_headers INTERFACE)
target_include_directories(my_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(my_headers INTERFACE cxx_std_17)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE my_headers)
```

`my_headers` 不会生成任何 `.a` 或 `.so`，但 `app` 链接到它后会自动获得头文件路径和 C++17 要求。这就是「把依赖当作目标」的威力。

---

**目标、属性、API 三者的关系**：

```mermaid
flowchart TD
    A["API 命令族<br/>target_* 系列"] -->|"设置 / 读取"| B["属性 Property<br/>INCLUDE_DIRECTORIES<br/>LINK_LIBRARIES<br/>COMPILE_DEFINITIONS"]
    A -->|"创建 / 操作"| C["目标 Target<br/>可执行目标、库目标、导入目标"]
    C -->|"持有"| B
    B -->|"决定"| D["最终编译与链接参数"]
    E["全局目录命令<br/>include_directories / link_libraries"] -.->|"污染当前目录所有目标"| C
```

## 三、属性（Property）：目标真正携带的信息

CMake 的属性按作用范围分三类，这个划分直接决定了对应 API 的名字：

| 作用域 | 典型属性 | 设置方式 |
| --- | --- | --- |
| 全局（Global） | `CMAKE_CXX_STANDARD`、`BUILD_SHARED_LIBS` | `set(... CACHE ...)` 或 `set_property(GLOBAL ...)` |
| 目录（Directory） | `CMAKE_RUNTIME_OUTPUT_DIRECTORY`、`CMAKE_CXX_FLAGS` | `set(...)`、`set_property(DIRECTORY ...)` |
| 目标（Target） | `INTERFACE_INCLUDE_DIRECTORIES`、`LINK_LIBRARIES`、`CXX_STANDARD`、`OUTPUT_NAME` | `target_*` 系列、`set_target_properties` |

目标属性又分成两组，这是理解属性传递的钥匙：

- **本地属性（LOCAL）**：只影响这个目标自己的编译链接，如 `INCLUDE_DIRECTORIES`、`COMPILE_DEFINITIONS`、`LINK_LIBRARIES`；
- **接口属性（INTERFACE）**：向外暴露、会传播给链接它的目标，如 `INTERFACE_INCLUDE_DIRECTORIES`、`INTERFACE_COMPILE_DEFINITIONS`、`INTERFACE_LINK_LIBRARIES`。

`PUBLIC / PRIVATE / INTERFACE` 本质上就是在决定「把属性写进哪一组」。第 08 篇会把这个推导过程完整画出来。

### 3.1 查看目标的真实属性

调试时可以用 `get_target_property` 打印：

```cmake
get_target_property(incs mathlib INTERFACE_INCLUDE_DIRECTORIES)
message(STATUS "mathlib interface includes: ${incs}")
```

更彻底的办法是让 CMake 输出实际编译命令：

```bash
cmake -S demo -B demo/build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

生成的 `build/compile_commands.json` 里能看到每个源文件最终使用的完整 `-I`、`-D`、`-std=` 参数，VSCode 的 clangd / C/C++ 扩展也用它做智能提示。**排「头文件找不到」「宏没生效」类问题时，这是最有力的证据。**

---

## 四、API：目标驱动的命令族

现代 CMake 提供了一整套 `target_*` API，统一形如 `target_<动作>(<目标> <作用域> <值>...)`：

| API | 作用 | 常见作用域 |
| --- | --- | --- |
| `target_include_directories` | 添加头文件搜索路径 | `PRIVATE` / `PUBLIC` / `INTERFACE` |
| `target_link_libraries` | 声明链接依赖 | `PRIVATE` / `PUBLIC` / `INTERFACE` |
| `target_compile_definitions` | 添加 `-D` / `/D` 宏 | 同上 |
| `target_compile_options` | 添加编译选项（如 `-Wall`） | 同上 |
| `target_compile_features` | 声明所需语言特性（如 `cxx_std_17`） | 同上 |
| `target_link_options` | 添加链接器选项 | 同上 |
| `target_link_directories` | 添加库搜索路径（尽量少用，优先用完整库目标） | 同上 |
| `target_precompile_headers` | 预编译头（CMake 3.16+） | `PRIVATE` |
| `set_target_properties` | 设置任意目标属性 | — |

把这些 API 用熟，90% 的日常 CMake 编写就不必再翻文档。

---

**CMake 目标分类一览**：

```mermaid
flowchart TD
    A["Target 目标"] --> B["二进制目标"]
    A --> C["伪目标 / 特殊目标"]
    B --> B1["add_executable 可执行文件"]
    B --> B2["add_library STATIC 静态库"]
    B --> B3["add_library SHARED 动态库"]
    B --> B4["add_library MODULE 模块"]
    B --> B5["add_library INTERFACE 头文件库"]
    B --> B6["add_library IMPORTED 导入目标"]
    C --> C1["ALIAS 别名目标"]
    C --> C2["custom_target 自定义目标"]
```

## 五、一个反例：为什么全局写法容易崩

假设工程里有 `app`（C++17）和 `legacy`（只能用 C++11）两个目标：

```cmake
# 反面教材
set(CMAKE_CXX_STANDARD 17)
add_executable(app main.cpp)
add_executable(legacy old.cpp)
```

`legacy` 会被强行拉到 C++17，可能直接编译失败。改成目标级：

```cmake
add_executable(app main.cpp)
set_target_properties(app PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

add_executable(legacy old.cpp)
set_target_properties(legacy PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON)
```

或者更推荐用可传播的特性声明：

```cmake
target_compile_features(app PRIVATE cxx_std_17)
target_compile_features(legacy PRIVATE cxx_std_11)
```

**结论：能挂在目标上就别写成全局变量。** 这是现代 CMake 最核心的一条工程纪律。

---

## 下一篇

`target_include_directories` 和 `target_link_libraries` 是使用频率最高的两个 API。下一篇用 `demo` 里的真实依赖关系，把它们的写法、作用域和调试方法讲透。
