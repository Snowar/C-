# CMake 从零开始（七）：`target_include_directories` 与 `target_link_libraries`

> 标签：`#CMake` `#C++` `#现代CMake`
> 配套示例：`demo/mathlib/CMakeLists.txt`、`demo/app/CMakeLists.txt`

---

## 本篇目标

这两个 API 承担了 CMake 里 80% 的依赖声明工作：一个解决「头文件去哪找」，一个解决「链接哪些库、依赖如何传播」。本篇从 `demo` 的真实代码出发，讲清写法和验证手段。

---

## 一、`target_include_directories`：给目标挂头文件路径

### 1.1 基本签名

```cmake
target_include_directories(<target> [SYSTEM] [BEFORE]
    <INTERFACE|PUBLIC|PRIVATE> [items...]
    [<INTERFACE|PUBLIC|PRIVATE> [items...] ...])
```

`demo/mathlib/CMakeLists.txt`：

```cmake
add_library(mathlib STATIC src/math.cpp)

target_include_directories(mathlib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)
```

解释：

- `mathlib/src/math.cpp` 里写 `#include "mathlib/math.h"`，需要 `demo/mathlib/include` 在搜索路径中 → 这是库**自己**编译时的需求；
- `demo/app/main.cpp` 里同样 `#include "mathlib/math.h"`，但 app 目录里并没有 `include/` → 这是**消费者**编译时的需求；
- 两边都需要，所以用 `PUBLIC`。

如果某个头文件目录只在库内部实现里用（比如 `src/internal/`，不暴露给调用方），就用 `PRIVATE`，避免把内部实现细节泄漏给上游。

### 1.2 绝对路径与生成器表达式

`target_include_directories` 里建议写**绝对路径**（以 `CMAKE_CURRENT_SOURCE_DIR` 等变量拼接），不要写相对路径：相对路径会被解释为相对于 `CMAKE_CURRENT_SOURCE_DIR`，在跨目录传递时容易出错。

`$<BUILD_INTERFACE:...>` / `$<INSTALL_INTERFACE:...>` 的作用是区分两种使用阶段：

```text
在当前构建树里编译 app：   使用 $<BUILD_INTERFACE:...>  → demo/mathlib/include
安装后由下游 find_package： 使用 $<INSTALL_INTERFACE:...> → <prefix>/include
```

这样同一份 `install(EXPORT)` 出来的目标，既能在源码构建里用，也能在被安装后用，不需要维护两份配置。第 10 篇会完整验证。

### 1.3 `SYSTEM` 与 `BEFORE`

- `SYSTEM`：把路径标为系统头文件目录，编译器抑制其中的警告（接入第三方库时常用：`target_include_directories(app SYSTEM PRIVATE ${fmt_SOURCE_DIR}/include)`）；
- `BEFORE`：把路径插到搜索列表前面，用于覆盖同名头文件（谨慎使用）。

---

## 二、`target_link_libraries`：声明链接依赖

### 2.1 基本签名

```cmake
target_link_libraries(<target>
    <PRIVATE|PUBLIC|INTERFACE> <item>...
    [<PRIVATE|PUBLIC|INTERFACE> <item>...] ...)
```

`demo/app/CMakeLists.txt`：

```cmake
add_executable(demo_app main.cpp)
target_link_libraries(demo_app PRIVATE mathlib)
```

`<item>` 可以是：

| 类型 | 示例 | 说明 |
| --- | --- | --- |
| 本项目目标名 | `mathlib` | **最推荐**，CMake 自动建立构建顺序并传递属性 |
| 导入目标 | `Demo::mathlib`、`Qt6::Widgets` | `find_package` 创建的目标，同样自动传递属性 |
| 完整库文件路径 | `${CMAKE_SOURCE_DIR}/third/lib/libfoo.a` | 无法用目标表示时的兜底 |
| 平台库名 | `pthread`、`m`、`ws2_32` | 系统库，注意平台差异 |
| 链接器标志 | `-Wl,--whole-archive` | 特殊情况使用，推荐改用 `target_link_options` |

**尽量传目标名而不是裸路径**：目标名携带了「头文件路径、编译要求、传递依赖、构建顺序」等全部信息；裸路径只是一条链接参数。

### 2.2 它同时做了两件事

`target_link_libraries(app PRIVATE mathlib)` 不只是给链接命令追加 `libmathlib.a`，还会：

1. 建立**构建依赖**：`app` 会等 `mathlib` 构建完成后才链接（实测输出中 `[3/6] Linking CXX static library mathlib\libmathlib.a` 排在 `[6/6] Linking CXX executable app\demo_app.exe` 之前）；
2. 按作用域传递 `mathlib` 的接口属性（如 `INTERFACE_INCLUDE_DIRECTORIES`）给 `app`——这就是为什么 `app/main.cpp` 不用再手动写 `target_include_directories` 也能 `#include "mathlib/math.h"`。

### 2.3 旧式 `link_libraries` 为什么不推荐

```cmake
# 不推荐
link_libraries(mathlib)
add_executable(app1 a.cpp)
add_executable(app2 b.cpp)   # 两个都链接了 mathlib，且没有依赖顺序管理
```

它是目录级的全局设置，既污染所有后续目标，也不如目标式依赖清晰。现代 CMake 一律用 `target_link_libraries`。

---

**两个核心命令各自影响什么**：

```mermaid
flowchart LR
    A["target_include_directories"] -->|"写入 INCLUDE_DIRECTORIES / INTERFACE_INCLUDE_DIRECTORIES"| D["编译期 -I 参数"]
    B["target_link_libraries"] -->|"写入 LINK_LIBRARIES / INTERFACE_LINK_LIBRARIES"| E["链接期库依赖与传递"]
    B -->|"PUBLIC / INTERFACE 时"| F["依赖方的 -I 与编译宏"]
    D --> G["最终编译命令"]
    E --> H["最终链接命令"]
```

## 三、实测：依赖是怎么体现在编译命令里的

用 `CMAKE_EXPORT_COMPILE_COMMANDS=ON` 生成编译数据库：

```bash
cmake -S demo -B demo/build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

打开 `demo/build/compile_commands.json`，`app/main.cpp` 对应的命令里能看到 `-I.../demo/mathlib/include` 和 `-std=gnu++17`，这些正是通过 `mathlib` 的 `PUBLIC` 属性传递过来的，而不是在 `app/CMakeLists.txt` 里手写的。

当出现「找不到头文件」「宏没生效」时，按这个顺序排查：

1. 看 `compile_commands.json` 里实际的参数；
2. 回查提供依赖的目标是否把属性声明成了 `PUBLIC` 或 `INTERFACE`（误写 `PRIVATE` 是最常见原因）；
3. 确认 `target_link_libraries` 的目标名拼写正确（拼错时 CMake 可能把它当成裸库名传给链接器，报 `cannot find -lfoo`）。

---

## 四、三者作用域速记

| 作用域 | 属性写进 | 对自身生效 | 对链接它的目标生效 |
| --- | --- | --- | --- |
| `PRIVATE` | 本地属性 | 是 | 否 |
| `INTERFACE` | 接口属性 | 否 | 是 |
| `PUBLIC` | 两者都写 | 是 | 是 |

举一个典型的三层依赖 `app → libA → libB`：

- `libB` 的头文件需要暴露给 `libA`，`libA` 不需要把它再暴露给 `app` → `libA` 用 `PRIVATE` 链接 `libB`；
- `libB` 的头文件是 `libA` 公共 API 的一部分（比如 `libA/math.h` 里 `#include "libB/vec.h"`）→ `libA` 必须用 `PUBLIC` 链接 `libB`，这样 `app` 才能找到 `libB/vec.h`。

完整推导过程见下一篇。

---

**PUBLIC / PRIVATE / INTERFACE 的作用位置**：

```mermaid
flowchart LR
    A["目标自身编译"] -->|"PRIVATE + PUBLIC"| B["INCLUDE_DIRECTORIES"]
    C["依赖方编译"] -->|"INTERFACE + PUBLIC"| D["INTERFACE_INCLUDE_DIRECTORIES"]
    E["目标自身链接"] -->|"PRIVATE + PUBLIC"| F["LINK_LIBRARIES"]
    G["依赖方链接"] -->|"INTERFACE + PUBLIC"| H["INTERFACE_LINK_LIBRARIES"]
```

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 消费者报 `No such file or directory` | 库的头文件目录误用了 `PRIVATE` | 改为 `PUBLIC` 或 `INTERFACE` |
| `cannot find -lfoo` | 目标名拼错，或传了裸库名但没加链接目录 | 检查目标名，优先用目标而非裸库路径 |
| 链接顺序报 `undefined reference` | 依赖循环，或混用了裸库路径导致 CMake 无法重排 | 改用目标依赖，消除循环 |
| 静态库里的符号没进最终程序 | 链接器只抽取被引用的 `.o`，且依赖顺序不对 | 用目标依赖让 CMake 处理顺序 |

---

## 下一篇

`PRIVATE / INTERFACE / PUBLIC` 是 CMake 面试的高频考点，也是工程里最容易写错的地方。下一篇用一条完整的依赖链，把属性传递的计算规则一步步推出来。
