# CMake 从零开始（十五）：`if` 表达式与变量引用

> 标签：`#CMake` `#CMake语法` `#C++`

---

## 本篇目标

`if()` 看着像大多数语言的条件语句，但它的「真值判定」和「变量解引用」规则很有 CMake 自己的脾气。本篇把真值表、比较操作和 CMP0054 讲清楚，顺便给出变量引用的三种写法。

---

## 一、`if` 的基本形式

```cmake
if(<condition>)
    ...
elseif(<condition>)
    ...
else()
    ...
endif()
```

条件支持 `NOT`、`AND`、`OR` 和括号分组，优先级从高到低为：括号 > `NOT` > `AND` > `OR`：

```cmake
if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
   AND NOT WIN32)
    target_compile_options(demo_app PRIVATE -Wall -Wextra)
endif()
```

---

## 二、真值表（最容易踩坑的地方）

`if(<constant>)` 中，以下常量为**假**：

```text
0  OFF  NO  FALSE  N  IGNORE  NOTFOUND  ""（空字符串）  以 "-NOTFOUND" 结尾的字符串
```

其余常量为**真**（包括 `1`、`ON`、`YES`、`TRUE`、`Y`、任意非零数字、任意其他非空字符串）。

关键差异：

- 数字 `0` 为假，但字符串 `"0"` 在作为常量时也是假；
- `find_*` 命令找不到结果时会写入 `<VAR>-NOTFOUND`，它天然为假，所以可以直接 `if(MY_LIB)` 判断；
- **未定义变量**在 `if(VAR)` 中为假；
- 一个常见陷阱：字符串 `"OFF"` 作为常量为假，`if("${MY_VAR}")` 当 `MY_VAR` 未定义时会变成 `if("")` 为假；但如果 `MY_VAR` 被设成字符串 `"NOTFOUND"`，同样为假。判断「变量是否定义」请显式用 `if(DEFINED MY_VAR)`，判断「开关是否打开」用 `if(MY_OPTION)`。

---

**`if` 表达式的求值顺序**：

```mermaid
flowchart TD
    A["if 表达式"] --> B{"是带引号的常量<br/>CMP0054 NEW?"}
    B -->|"是"| C["当字符串常量处理，不做变量解引用"]
    B -->|"否"| D["先查同名变量并解引用"]
    D --> E{"解引用后结果"}
    E -->|"真值常量"| F["为真"]
    E -->|"假值常量或空"| G["为假"]
    E -->|"其它字符串"| H["按变量名再求值"]
```

## 三、比较操作

### 3.1 数字比较

```cmake
if(CMAKE_SIZEOF_VOID_P EQUAL 8)     # 64 位
if(COUNT LESS 10)
if(VERSION GREATER 3)
```

| 操作符 | 含义 |
| --- | --- |
| `EQUAL` / `NOT EQUAL` | 等于 / 不等于 |
| `LESS` / `GREATER` | 小于 / 大于 |
| `LESS_EQUAL` / `GREATER_EQUAL` | 小于等于 / 大于等于（CMake 3.7+） |

注意：如果比较的操作数不是合法数字，会按变量/字符串处理甚至报错，不保证数字语义。

### 3.2 字符串与版本比较

```cmake
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
if("${CMAKE_BUILD_TYPE}" MATCHES "^Debug$")
if(CMAKE_VERSION VERSION_LESS 3.18)
```

| 操作符 | 含义 |
| --- | --- |
| `STREQUAL` / `STRNOT EQUAL` | 字符串相等 / 不等 |
| `STRLESS` / `STRGREATER` | 字典序 |
| `VERSION_LESS` / `VERSION_EQUAL` / `VERSION_GREATER` | 按版本号规则比较（如 1.10 > 1.9） |
| `MATCHES` | 正则匹配，捕获组存入 `CMAKE_MATCH_1` 等 |

### 3.3 文件、目标与存在性判断

```cmake
if(EXISTS "${CMAKE_SOURCE_DIR}/config.ini")
if(IS_DIRECTORY "${CMAKE_SOURCE_DIR}/cmake")
if(TARGET mathlib)
if(DEFINED BUILD_SHARED_LIBS)
if(COMMAND my_function)
if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.18")
```

| 判断 | 用途 |
| --- | --- |
| `EXISTS` / `IS_DIRECTORY` / `IS_SYMLINK` / `IS_ABSOLUTE` | 文件系统状态 |
| `DEFINED` | 变量是否已定义（含缓存变量、环境变量 `DEFINED ENV{X}`） |
| `TARGET` | 目标是否已存在（写条件依赖时非常有用） |
| `COMMAND` | 命令/函数是否可调用 |
| `POLICY CMPxxxx` | 某条策略是否已知 |

`if(TARGET ...)` 的实用场景：避免重复创建目标，或按可选依赖是否成功导入来切换分支：

```cmake
if(TARGET fmt::fmt)
    target_link_libraries(app PRIVATE fmt::fmt)
else()
    message(WARNING "fmt not found, logging disabled")
endif()
```

---

## 四、CMP0054：带引号的变量到底算什么

这是 CMake 历史上最著名的策略之一。考虑：

```cmake
set(VAR "HELLO")
if("${VAR}" STREQUAL "HELLO")
    message(STATUS "match")
endif()
```

- **CMP0054 = OLD**（老 CMake）：先解引用，把 `"${VAR}"` 展开成 `"HELLO"` 后再当作变量名查一次；
- **CMP0054 = NEW**（CMake 3.1+，且 `cmake_minimum_required(VERSION 3.1)` 以上默认）：带引号的 `"${VAR}"` 就是字符串字面量，不再二次解引用。

CMake 4.x 已进一步清理旧策略兼容，现代写法只需记住两条铁律：

1. **比较字符串时用带引号的字面量**：`if("${VAR}" STREQUAL "abc")`；
2. **判断开关/真值时用不带引号的变量名**：`if(MY_OPTION)`、`if(TARGET mathlib)`、`if(DEFINED VAR)`。

不要把这两类混写，例如 `if("${MY_OPTION}")` 在变量未定义时会变成 `if("")` 假，看起来没事，但一旦 `MY_OPTION` 被设成字符串 `"OFF"`，行为就和 `if(MY_OPTION)` 一致地假；真正危险的是老代码里带引号又触发二次解引用的情形。统一按上面两条写就不会踩坑。

---

**CMP0054 新旧行为对照**：

```mermaid
flowchart LR
    A["if(FOO)"] --> B{"FOO 变量存在?"}
    B -->|"存在"| C["先取变量值，再按真值表判断"]
    B -->|"不存在"| D["把字面量 FOO 当变量名再求值，结果为假"]
    E["if("FOO") CMP0054 NEW"] --> F["直接当字符串常量 FOO"]
    E2["if("FOO") CMP0054 OLD"] --> G["解引用成变量值，容易出意外"]
```

## 五、变量引用的三种语法

| 写法 | 读取来源 | 典型用途 |
| --- | --- | --- |
| `${VAR}` | 普通变量 → 缓存变量 → 环境变量 | 日常最常用 |
| `$CACHE{VAR}` | 只读缓存变量，绕过同名普通变量 | 读取用户通过 `-D` 传入的原始值 |
| `$ENV{VAR}` | 环境变量 | 读取 PATH、CI 环境变量 |

在字符串里 `\${VAR}` 可以转义，阻止展开（生成代码模板时常用）：

```cmake
set(CODE "message(\"\${MY_VAR}\")")   # 得到字面文本 ${MY_VAR}
```

### 5.1 列表与分号

CMake 的「列表」本质是用分号分隔的字符串：

```cmake
set(SOURCES a.cpp b.cpp c.cpp)         # 等价于 "a.cpp;b.cpp;c.cpp"
foreach(f IN LISTS SOURCES)            # 逐个取 a.cpp、b.cpp、c.cpp
    message(STATUS "source: ${f}")
endforeach()
```

因此给命令传列表时**一般不要加引号**（加了会变成单个含分号的字符串，虽然很多命令仍能正确拆分，但在字符串比较、正则等场景会产生歧义）；而传单个路径（可能含空格）时**应该加引号**：

```cmake
target_include_directories(app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
```

---

## 六、常见坑速查

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `if("${VAR}" STREQUAL "ON")` 行为反常 | 老策略下字符串被二次解引用 | 用 `if(VAR)` 判断开关，或确保 `cmake_minimum_required >= 3.1` |
| 版本号比较 1.10 < 1.9 | 用了字符串比较 `STRLESS` | 改用 `VERSION_LESS` |
| `if(DEFINED VAR)` 为真但 `${VAR}` 为空 | 变量被定义为空字符串 | 需要同时判断 `NOT VAR STREQUAL ""` |
| 路径带空格时配置失败 | 变量没加引号 | 路径参数统一用 `"${VAR}"` |
| `NOTFOUND` 被当成真 | 把 `-NOTFOUND` 拼进了别的字符串 | 用 `find_*` 的结果直接判断，或显式检查 `MATCHES "NOTFOUND$"` |

---

## 下一篇

看完条件判断，剩下就是循环和自定义函数。下一篇讲 `foreach`、`while`、`function`/`macro` 与参数解析，让你能写出可复用的 CMake 工具函数。
