# CMake 从零开始（八）：彻底搞懂属性传递机制（`PRIVATE` / `INTERFACE` / `PUBLIC`）

> 标签：`#CMake` `#C++` `#现代CMake` `#面试`
> 配套示例：`demo/`（`mathlib` → `demo_app` / `test_math`）

---

## 本篇目标

这是整个 CMake 学习里最值得花时间的一个知识点，也是 C++ 工程岗面试的高频题。本篇不靠背结论，而是从「属性怎么算出来的」推导出 `PRIVATE / INTERFACE / PUBLIC` 的全部行为。

---

## 一、问题从哪来

假设有三个目标：

```text
app  ──链接──>  libA  ──链接──>  libB
```

现在问两个问题：

1. `app` 编译时要不要知道 `libB` 的头文件路径？
2. `app` 链接时要不要带上 `libB` 的库文件？

答案取决于 `libA` 是怎么链接 `libB` 的——也就是 `PRIVATE / INTERFACE / PUBLIC` 三个关键字。它们不是「权限修饰符」，而是**属性写进哪里**的声明。

---

## 二、先分清两类属性

每个目标身上都有两组相关属性：

| 组 | 典型属性 | 谁会用到 |
| --- | --- | --- |
| **本地属性（LOCAL）** | `INCLUDE_DIRECTORIES`、`COMPILE_DEFINITIONS`、`COMPILE_OPTIONS`、`LINK_LIBRARIES` | 编译/链接**这个目标自己**时 |
| **接口属性（INTERFACE）** | `INTERFACE_INCLUDE_DIRECTORIES`、`INTERFACE_COMPILE_DEFINITIONS`、`INTERFACE_COMPILE_OPTIONS`、`INTERFACE_LINK_LIBRARIES` | **链接这个目标的上游**编译时 |

`PRIVATE / INTERFACE / PUBLIC` 的作用就是决定「这条声明写进哪一组」：

| 关键字 | 写进本地属性 | 写进接口属性 | 直观含义 |
| --- | --- | --- | --- |
| `PRIVATE` | 是 | 否 | 只有我自己用，不传给别人 |
| `INTERFACE` | 否 | 是 | 我自己不用，只给链接我的人用 |
| `PUBLIC` | 是 | 是 | 我和链接我的人都要用 |

以 `target_include_directories(libA ...)` 为例：

- `PRIVATE include/`：只给 `libA` 自己的 `.cpp` 加 `-I`；
- `INTERFACE include/`：不给 `libA` 自己加，只写到 `INTERFACE_INCLUDE_DIRECTORIES`，给上游加；
- `PUBLIC include/`：`libA` 自己和上游都加 `-I`。

**一个自检口诀**：「这个头文件/宏/库，是只对当前目标的实现可见，还是出现在当前目标的公共头文件里？」前者 `PRIVATE`，后者 `PUBLIC`；纯头文件库或只定义接口约束时用 `INTERFACE`。

---

## 三、把整个依赖链算一遍

设依赖链为 `main → libcurl → libz`，并考虑 `main` 还直接用了 `fmt`：

```cmake
# libcurl/CMakeLists.txt
target_include_directories(libcurl PUBLIC include)
target_link_libraries(libcurl PRIVATE libz)

# main/CMakeLists.txt
add_executable(main main.cpp)
target_link_libraries(main PRIVATE libcurl)
```

CMake 计算 `main` 的最终构建参数时，大致按下面规则递归展开：

```text
main 的编译参数 =
      main 自己的 LOCAL 属性
    + 递归收集 main 依赖链上所有目标的 INTERFACE_* 属性
      （这里得到 libcurl 的 include，但拿不到 libz 的 include，因为 libcurl 对 libz 用了 PRIVATE）

main 的链接参数 =
      main 自己的 LINK_LIBRARIES（libcurl）
    + 递归收集依赖链上的 INTERFACE_LINK_LIBRARIES
      （libcurl 对 libz 是 PRIVATE，不会写进 INTERFACE_LINK_LIBRARIES；
        但 libz 仍是 libcurl 的本地链接依赖，静态库场景下 CMake 会把它传递进最终链接行，
        保证符号能被解析；动态库场景下则不需要向上暴露）
```

这里有个容易混淆的细节需要说准：

- `PRIVATE` 的含义是「**不向上传播接口属性**」，不是「不链接」。`libcurl` 自己确实链接了 `libz`，静态库被链接进 `main` 时，CMake 会把 `libz` 一并加到最终链接命令里（因为静态库只是目标文件归档，符号必须在最终可执行链接时解析）；
- 但 `main` 的**编译阶段**看不到 `libz` 的头文件与宏——这正是 `PRIVATE` 想要表达的封装性。

如果 `libcurl` 的公共头文件里直接 `#include <zlib.h>`，那么 `libcurl` 对 `libz` 就必须写 `PUBLIC`（或把需要的头文件路径单独 `INTERFACE` 暴露出去），否则 `main` 编译时会报找不到 `zlib.h`：

```cmake
target_link_libraries(libcurl PUBLIC libz)
```

**依赖链 main → libcurl → libz 的属性流向**：

```mermaid
flowchart TD
    M["main 可执行文件"] -->|"PRIVATE 链接 libcurl"| L["libcurl"]
    L -->|"PRIVATE 链接 libz"| Z["libz"]
    L -->|"PUBLIC include 向上传给 main"| M
    Z -.->|"PRIVATE 不向上暴露头文件与宏"| M
    Z -.->|"静态库场景仍进入最终链接行以解析符号"| M
```

### 3.1 三种写法的对照实验

假设 `libB` 暴露了 `include/b.h` 和宏 `LIBB_ENABLE=1`，`libA` 的公共头文件里 `#include "b.h"`，`app` 链接 `libA`：

| `libA` 链接 `libB` 的方式 | `libA` 自己能用 `b.h` 吗 | `app` 能用 `b.h` 吗 | `app` 能拿到 `LIBB_ENABLE` 吗 |
| --- | --- | --- | --- |
| `PRIVATE` | 能 | **不能**（编译报错） | 不能 |
| `INTERFACE` | 不能（编译报错） | 能 | 能 |
| `PUBLIC` | 能 | 能 | 能 |

`INTERFACE` 的典型用途不是「链接一个真正要用的库」，而是：

1. **纯头文件库**：没有 `.cpp`，不需要编译自己，只提供头文件和宏：
   ```cmake
   add_library(span_lite INTERFACE)
   target_include_directories(span_lite INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
   target_compile_features(span_lite INTERFACE cxx_std_20)
   ```
2. **只给上游施加约束**：比如要求所有链接它的目标开启某个编译警告选项，但库自身实现不开启。

---

## 四、一个真实场景：什么时候该用哪个

回到 `demo`：

```cmake
# mathlib/CMakeLists.txt
target_include_directories(mathlib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)
target_compile_features(mathlib PUBLIC cxx_std_17)

# app/CMakeLists.txt
target_link_libraries(demo_app PRIVATE mathlib)
```

- `mathlib` 的头文件目录是它**对外 API 的一部分**（`app/main.cpp` 要 `#include "mathlib/math.h"`），所以 `PUBLIC`；
- `cxx_std_17` 也是 API 约束：消费者用这个头文件编译时至少要 C++17，所以 `PUBLIC`；
- `demo_app` 是最终可执行文件，没有上游，所以链接 `mathlib` 用 `PRIVATE` 即可（写 `PUBLIC` 也能跑，但语义上没有意义）。

再看一个反例：如果 `mathlib` 内部用了 `fmt` 做日志，但 `mathlib/math.h` 里没有暴露任何 `fmt` 类型，那么：

```cmake
target_link_libraries(mathlib PRIVATE fmt::fmt)
```

`fmt` 参与 `mathlib` 内部实现和最终链接，但不会把 `fmt` 的头文件目录污染到 `demo_app` 的编译参数里。这正是良好封装。

---

## 五、怎么验证属性真的传过去了

不要靠猜，直接看生成的命令：

```bash
# 方式一：编译数据库（推荐）
cmake -S demo -B demo/build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
# 查看 compile_commands.json 中 app/main.cpp 的 -I 与 -D

# 方式二：打印详细构建命令
cmake --build demo/build --verbose
# Ninja 也可以用：ninja -v

# 方式三：在 CMakeLists.txt 里直接打印接口属性
get_target_property(mathlib_incs mathlib INTERFACE_INCLUDE_DIRECTORIES)
message(STATUS "mathlib INTERFACE includes = ${mathlib_incs}")
```

当出现「我明明写了 `target_include_directories`，为什么消费者还是找不到头文件」时，十有八九是把 `PUBLIC` 写成了 `PRIVATE`，用上面任一方式一验便知。

---

**CMake 计算一个目标最终参数的递归过程**：

```mermaid
flowchart TD
    A["目标 T"] --> B["收集 T 自身的 LOCAL 属性"]
    A --> C["递归遍历 T 的依赖链"]
    C --> D["收集每个依赖的 INTERFACE_* 属性"]
    D --> E["合并去重得到编译参数"]
    C --> F["收集 LINK_LIBRARIES 与 INTERFACE_LINK_LIBRARIES"]
    F --> G["按依赖顺序生成最终链接行"]
    E --> H["写入 compile_commands.json / 构建规则"]
    G --> H
```

## 六、面试怎么回答

如果面试官问「CMake 里 `PRIVATE / PUBLIC / INTERFACE` 有什么区别」，可以按这个顺序答：

> 这三个关键字控制**依赖属性的传播方向**，本质上是决定把配置写进目标的本地属性、接口属性，还是两者都写。
> `PRIVATE` 只作用于当前目标，不向上传播；`INTERFACE` 只作用于链接它的上游目标，当前目标自己不用；`PUBLIC` 两者都生效。
> 典型用法：库实现内部用到的依赖用 `PRIVATE`；出现在公共头文件里的依赖用 `PUBLIC`；纯头文件库或只想给上游施加约束用 `INTERFACE`。
> 对静态库来说，`PRIVATE` 依赖虽然在编译阶段不向上暴露头文件，但符号仍会参与最终链接；对动态库则已封装在 `.so`/`.dll` 内部，不需要向上传递。

能补一句「我一般通过 `compile_commands.json` 或 `--verbose` 验证最终编译链接参数」，会显得是真写过工程而不是背八股。

---

## 七、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 上游找不到头文件 | 库把 `PUBLIC` 写成了 `PRIVATE` | 按 API 是否暴露头文件判断作用域 |
| 纯头文件库编译报「没有规则可构建目标」 | 用了 `add_library(foo STATIC)` 却没有源文件 | 改用 `add_library(foo INTERFACE)` |
| 链接报循环依赖 | `A` 和 `B` 互相 `target_link_libraries` | 抽公共部分为第三个目标，或用 `INTERFACE` 拆开接口与实现 |
| 第三方宏泄漏到整个工程 | 用了全局 `add_definitions` | 改为 `target_compile_definitions(... PRIVATE ...)` |

---

## 下一篇

工程变大后，必然要拆目录。下一篇讲 `add_subdirectory` 的作用域规则、路径变量的区别，以及静态库输出路径到底怎么定位。
