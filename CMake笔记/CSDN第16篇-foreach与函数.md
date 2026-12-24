# CMake 从零开始（十六）：`foreach`、`while` 与自定义函数

> 标签：`#CMake` `#CMake语法` `#C++`
> 配套示例：`demo/scripts/syntax.cmake`

---

## 本篇目标

读完开源工程的 `CMakeLists.txt`，会发现里面常有大量 `foreach` 遍历源文件/目标、`function` 封装重复逻辑。本篇把循环和函数一次讲透，并给出两个工程里直接能用的工具函数模板。

---

## 一、`foreach` 的四种常见形态

### 1.1 遍历显式列表

```cmake
foreach(n a b c)
    message(STATUS "item: ${n}")
endforeach()
```

### 1.2 `IN LISTS`：遍历 CMake 列表变量（最常用）

```cmake
set(NAMES a b c)
foreach(n IN LISTS NAMES)
    message(STATUS "item: ${n}")
endforeach()
```

可以同时遍历多个列表，也可以混用 `ITEMS`：

```cmake
foreach(src IN LISTS SRC_FILES ITEMS extra.cpp)
    ...
endforeach()
```

### 1.3 `RANGE`：按数字范围遍历

```cmake
foreach(i RANGE 1 5)          # 1,2,3,4,5
foreach(i RANGE 0 10 2)       # 0,2,4,6,8,10
foreach(i RANGE 3)            # 0,1,2,3
```

### 1.4 `ZIP_LISTS`：并行遍历多个列表（CMake 3.17+）

```cmake
set(NAMES app1 app2)
set(SRCS  a.cpp b.cpp)
foreach(name src ZIP_LISTS NAMES SRCS)
    add_executable(${name} ${src})
endforeach()
```

### 1.5 循环控制

```cmake
foreach(f IN LISTS FILES)
    if(NOT EXISTS "${f}")
        continue()      # CMake 3.2+
    endif()
    if(f STREQUAL "stop.cpp")
        break()
    endif()
    ...
endforeach()
```

`while(<condition>)` 语法类似，需要注意自己更新条件变量避免死循环：

```cmake
set(i 0)
while(i LESS 3)
    message(STATUS "i = ${i}")
    math(EXPR i "${i} + 1")
endwhile()
```

循环变量的作用域仅限循环体，循环结束后不再存在（除非循环外已有同名变量，此时会恢复原值）。

`demo/scripts/syntax.cmake` 实测输出：

```text
-- item: a
-- item: b
-- item: c
```

---

**`foreach` 的四种常见形态**：

```mermaid
flowchart TD
    A["foreach 循环"] --> B["foreach x IN ITEMS a b c<br/>遍历显式列表"]
    A --> C["foreach x IN LISTS MY_LIST<br/>遍历列表变量"]
    A --> D["foreach i RANGE 1 10<br/>数字范围"]
    A --> E["foreach a b IN ZIP_LISTS L1 L2<br/>并行遍历多个列表"]
    B --> F["循环体"]
    C --> F
    D --> F
    E --> F
    F --> G["break / continue 控制"]
```

## 二、`function`：带独立作用域的可复用逻辑

### 2.1 基本语法

```cmake
function(<name> [arg1 [arg2 ...]])
    ...
endfunction()
```

调用时按位置传参，函数内可用 `ARGC`（参数个数）、`ARGV0`/`ARGV1`...（按位置）、`ARGN`（多余参数）、`${arg1}`（形参名）：

```cmake
function(my_print arg)
    message(STATUS "function arg = ${arg}")
endfunction()
my_print("from function")
```

实测输出：

```text
-- function arg = from function
```

### 2.2 用 `cmake_parse_arguments` 解析关键字参数

复杂函数推荐用关键字风格，比一堆位置参数可读得多：

```cmake
include(CMakeParseArguments)   # CMake 3.5+ 已内置，可省略

function(add_my_target name)
    set(options ENABLE_LOG)
    set(oneValueArgs VERSION)
    set(multiValueArgs SOURCES LIBS)
    cmake_parse_arguments(MYT
        "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    add_executable(${name} ${MYT_SOURCES})
    if(MYT_ENABLE_LOG)
        target_compile_definitions(${name} PRIVATE ENABLE_LOG=1)
    endif()
    if(MYT_LIBS)
        target_link_libraries(${name} PRIVATE ${MYT_LIBS})
    endif()
endfunction()

add_my_target(demo_app
    ENABLE_LOG
    SOURCES main.cpp
    LIBS mathlib)
```

`cmake_parse_arguments(MYT ...)` 会生成 `MYT_ENABLE_LOG`、`MYT_VERSION`、`MYT_SOURCES`、`MYT_LIBS` 等变量，未传的为空。这是 CMake 内置模块（如 `FetchContent_Declare`）常用的参数风格。

### 2.3 返回值只能靠 `PARENT_SCOPE`

`function` 没有 `return <值>` 语法，要返回数据必须通过输出参数 + `PARENT_SCOPE`（第 14 篇已示例）：

```cmake
function(collect_cpp_files out_var dir)
    file(GLOB_RECURSE _files "${dir}/*.cpp")
    set(${out_var} "${_files}" PARENT_SCOPE)
endfunction()
```

`return()` 只用于提前退出函数或脚本文件，不携带返回值。

---

## 三、`function` 与 `macro` 的区别

| 维度 | `function` | `macro` |
| --- | --- | --- |
| 作用域 | **有独立作用域**，内部 `set` 不外泄 | **无独立作用域**，直接改调用方变量 |
| 参数 | 形参是真实变量 | 参数名是文本替换（类似 C 宏） |
| `return()` | 退出当前函数 | 退出调用它的外层作用域（危险） |
| 推荐度 | **默认首选** | 仅在确实需要修改调用方变量时用 |

一个体现差别的例子：

```cmake
macro(macro_set x)
    set(${x} "changed")
endmacro()
set(OUTER "original")
macro_set(OUTER)          # OUTER 变成 "changed"

function(func_set x)
    set(${x} "changed")
endfunction()
set(OUTER "original")
func_set(OUTER)           # OUTER 仍是 "original"，要传回需 PARENT_SCOPE
```

**经验规则：写工具函数一律用 `function`，需要回传就 `PARENT_SCOPE`；`macro` 只在明确知道副作用时使用。**

---

**`function` 与 `macro` 的关键差异**：

```mermaid
flowchart LR
    A["function"] --> A1["独立作用域"]
    A1 --> A2["变量修改默认不外泄"]
    A2 --> A3["返回值需 PARENT_SCOPE"]
    B["macro"] --> B1["文本展开，无独立作用域"]
    B1 --> B2["直接读写调用方变量"]
    B2 --> B3["return 会退出调用方"]
```

## 四、两个工程里能直接用的模板

### 4.1 批量给目标加编译警告

```cmake
function(apply_warning_flags target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

apply_warning_flags(demo_app)
apply_warning_flags(test_math)
```

### 4.2 批量注册测试

```cmake
function(add_simple_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE mathlib)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_simple_test(test_math tests/test_math.cpp)
```

注意函数里 `${target}` 必须是**已定义的目标**，所以调用要放在 `add_executable` 之后。

---

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 函数里设置的变量外面读不到 | `function` 有独立作用域 | 用 `set(VAR val PARENT_SCOPE)` |
| `PARENT_SCOPE` 从子目录设置后顶层读不到 | 只传向上一层目录 | 每层逐级传，或改用 `CACHE INTERNAL` |
| `cmake_parse_arguments` 拿不到参数 | 传参时忘了 `${ARGN}`，或多加了引号 | 调用写成 `... ${ARGN}`，不要 `"${ARGN}"` |
| `foreach` 遍历列表时元素带空格被拆开 | 列表本质是分号分隔字符串，空格也会成为分隔符 | 路径统一加引号，或避免路径含空格 |
| 误用 `macro` 导致外部变量被改 | `macro` 无作用域 | 优先用 `function` |

---

## 下一篇

语法基础齐了，接下来进入实战：拆解真实开源工程是怎么做平台检测、编译器探测和项目变量组织的。下一篇从环境检测与 Check 系列模块讲起。
