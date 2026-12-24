# CMake 从零开始（十四）：`message` 与三种变量、作用域

> 标签：`#CMake` `#CMake语法` `#C++`
> 配套示例：`demo/scripts/syntax.cmake`（`cmake -P` 可直接运行）

---

## 本篇目标

从这一篇开始进入 CMake 脚本语法。读真实开源项目的 `CMakeLists.txt` 时，最先要认全的就是 `message` 和三种变量（普通变量、缓存变量、环境变量），以及「函数作用域 / 目录作用域」这两道隐形墙。

---

## 一、`message`：调试的第一把工具

```cmake
message(<mode> "内容" "拼接内容" ...)
```

`message` 会把所有参数**直接拼接**输出，参数之间默认没有空格或分隔符，想加空格得自己写：

```cmake
message(STATUS "Demo version: " ${PROJECT_VERSION})
```

常用级别：

| 级别 | 行为 |
| --- | --- |
| `STATUS` | 普通状态信息，前面带 `--`，最常用 |
| `WARNING` | 警告，继续配置 |
| `AUTHOR_WARNING` | 项目作者警告（`WARN_DEPRECATED` 时显示，普通用户通常看不到） |
| `SEND_ERROR` | 报错但继续处理，最终不会生成构建系统 |
| `FATAL_ERROR` | 立即终止配置 |
| `VERBOSE` / `DEBUG` / `TRACE` | 更详细的信息，需要提高日志级别（`--log-level=...`）才显示 |
| `DEPRECATION` | 弃用警告，受相关策略控制 |
| 不带级别 | 原始输出，不 `--` 前缀 |

本机实测 `cmake -P demo/scripts/syntax.cmake`：

```text
-- === message levels ===
-- STATUS message
-- VAR = local
...
plain message
CMake Warning at ... (message):
  this is a warning
```

一个容易忽略的细节：**`STATUS` 等常规输出走 stdout，而 `WARNING` 和裸 `message()` 走 stderr**。在 CI 里重定向日志时，如果只看 stdout 可能丢掉警告。

调试时建议：

```cmake
message(STATUS "CMAKE_BUILD_TYPE = ${CMAKE_BUILD_TYPE}")
message(STATUS "CMAKE_CXX_COMPILER = ${CMAKE_CXX_COMPILER}")
get_target_property(_incs mathlib INTERFACE_INCLUDE_DIRECTORIES)
message(STATUS "mathlib incs = ${_incs}")
```

---

## 二、三种变量

### 2.1 普通变量（Normal Variable）

```cmake
set(VAR "value")
set(LIST a b c)              # 本质是分号分隔的字符串 "a;b;c"
list(APPEND LIST d)          # 用 list() 命令操作列表
unset(VAR)                   # 删除变量（变成未定义）
set(VAR "")                  # 设为空字符串（已定义但为空，与 unset 不同）
```

普通变量区分大小写，遵循作用域规则（见第四节），是写 `CMakeLists.txt` 时最常用的变量。

### 2.2 缓存变量（Cache Variable）

缓存变量保存在构建目录的 `CMakeCache.txt` 中，**跨多次配置持久化**，也是 `-D` 命令行参数作用的对象：

```cmake
set(MY_OPTION "default" CACHE STRING "description of MY_OPTION")
option(BUILD_TESTS "Build unit tests" ON)   # 等价于 BOOL 类型的 CACHE 变量
```

`CMakeCache.txt` 中长这样：

```text
MY_OPTION:STRING=default
BUILD_TESTS:BOOL=ON
CMAKE_CXX_COMPILER:FILEPATH=C:/.../c++.exe
```

类型包括 `STRING`、`BOOL`、`PATH`、`FILEPATH`、`INTERNAL`。`INTERNAL` 不在 `cmake-gui` 里显示。

关键规则：

- 首次配置写入缓存；**再次配置时，如果用户通过 `-D` 或 `cmake-gui` 改过值，`set(... CACHE ...)` 不会覆盖它**；
- 想强制覆盖需加 `FORCE`（谨慎使用，会覆盖用户的选择）：
  ```cmake
  set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)  # 一般不推荐强制改用户配置
  ```
- 用 `$CACHE{var}` 可以**绕过同名的普通变量直接读取缓存值**：
  ```cmake
  set(FOO "local")
  set(FOO "cached" CACHE STRING "test")
  message(STATUS "${FOO}")      # local（普通变量遮蔽缓存变量）
  message(STATUS "$CACHE{FOO}") # cached
  ```

### 2.3 环境变量（Environment Variable）

```cmake
message(STATUS "PATH = $ENV{PATH}")
set(ENV{MY_ENV} "value")      # 只影响当前 CMake 进程内的后续命令
```

环境变量用 `$ENV{NAME}` 读取，不写进 `CMakeCache.txt`，也不会传给之后单独运行的构建进程（除非显式通过 `ENVIRONMENT` 传给 `add_test` 等）。它常用于读取外部工具位置、CI 注入的开关：

```cmake
if(DEFINED ENV{CI})
    message(STATUS "Running in CI")
endif()
```

### 2.4 同名时谁优先

在 `if()` 等命令里引用一个名字时，查找顺序是：

1. **普通变量**（当前作用域可见的）
2. **缓存变量**
3. **环境变量**

所以如果系统里恰好有一个叫 `BUILD_TESTING` 的环境变量，而项目里也有同名缓存变量，先被读到的是普通/缓存变量，不会被环境变量意外覆盖。

---

**三种变量的来源与查找优先级**：

```mermaid
flowchart TD
    A["引用变量 VAR"] --> B["先查普通变量<br/>当前目录作用域 + 父目录继承"]
    B -->|"找到"| F["使用普通变量值"]
    B -->|"未找到"| C["再查缓存变量 CMakeCache.txt"]
    C -->|"找到"| G["使用缓存值"]
    C -->|"未找到"| D["最后查环境变量 ENV VAR"]
    D -->|"找到"| H["使用环境变量值"]
    D -->|"未找到"| E["为空字符串"]
```

## 三、作用域：函数与目录

### 3.1 函数作用域

`function()` 有**独立作用域**：函数内 `set()` 的变量在函数返回后消失；父作用域的变量函数内可读，但写会创建一个局部变量。

要把结果传回调用方，用 `PARENT_SCOPE`：

```cmake
function(detect_arch out_var)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(${out_var} "x64" PARENT_SCOPE)
    else()
        set(${out_var} "x86" PARENT_SCOPE)
    endif()
endfunction()

detect_arch(ARCH)
message(STATUS "ARCH = ${ARCH}")
```

注意 `PARENT_SCOPE` 只向上一层传，不会一路冒泡到顶层；而且设置后**当前函数内该变量的值并不会改变**，要同时用就用普通 `set` 再加一次 `PARENT_SCOPE`。

`macro()` 则**没有独立作用域**，宏里的 `set()` 直接改调用方的变量——这也是宏容易引发意外污染的原因，优先用 `function`。

### 3.2 目录作用域

`add_subdirectory()` 会创建新的目录作用域：

- 子目录**可以读**父目录定义的普通变量；
- 子目录里 `set()` 只影响自己和更深的子目录，**不会反向修改父目录**（类似「写时复制 COW」）；
- 要从子目录把值传回父目录，同样用 `PARENT_SCOPE`：

```cmake
# mathlib/CMakeLists.txt
set(MATHLIB_VERSION "1.0" PARENT_SCOPE)
```

顶层缓存变量（`CACHE`）则是全局可见、跨目录共享的，所以 `CMAKE_CXX_COMPILER`、`BUILD_SHARED_LIBS` 这类设置能在所有子目录读到。

### 3.3 作用域总结表

| 变量类型 | 可见范围 | 是否持久化到 CMakeCache.txt |
| --- | --- | --- |
| 普通变量 | 当前目录及子目录（读）；函数内另起作用域 | 否 |
| 缓存变量 | 全局 | 是 |
| 环境变量 | 当前 CMake 进程 | 否 |

---

**目录作用域与函数作用域的隔离**：

```mermaid
flowchart TD
    A["顶层目录作用域"] --> B["子目录 mathlib/ 作用域"]
    A --> C["子目录 app/ 作用域"]
    A --> D["function 内部作用域"]
    B -->|"子目录修改的变量不影响父目录"| A
    C -->|"子目录修改的变量不影响父目录"| A
    D -->|"默认修改不回写父作用域"| A
    D -.->|"PARENT_SCOPE 显式回写"| A
    B -.->|"CACHE INTERNAL 全局可见"| C
```

## 四、实战小脚本

`demo/scripts/syntax.cmake`：

```cmake
message(STATUS "=== message levels ===")
message("plain message")
message(WARNING "this is a warning")
message(STATUS "STATUS message")

set(VAR "local")
message(STATUS "VAR = ${VAR}")

set(CACHE_VAR "hello" CACHE STRING "a cache var")
message(STATUS "CACHE_VAR = ${CACHE_VAR} / $CACHE{CACHE_VAR}")

if(DEFINED ENV{PATH})
    message(STATUS "ENV{PATH} is defined")
endif()
```

运行 `cmake -P demo/scripts/syntax.cmake` 实测输出：

```text
-- === message levels ===
-- STATUS message
-- VAR = local
-- CACHE_VAR = hello / hello
-- ENV{PATH} is defined
```

（脚本模式下没有 `CMakeCache.txt`，缓存变量只存在于本次进程；在配置模式下才会写入构建目录的 `CMakeCache.txt`。）

---

## 下一篇

变量能读了，下一步就是条件判断。`if` 的「真值表」和 CMake 4.x 对带引号变量的策略变化，是很容易写出隐蔽 bug 的地方，下一篇逐条拆开。
