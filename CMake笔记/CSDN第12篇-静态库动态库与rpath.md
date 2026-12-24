# CMake 从零开始（十二）：静态库与动态库的区别、rpath 与动态库查找

> 标签：`#CMake` `#C++` `#动态库` `#Linux` `#rpath`

---

## 本篇目标

「链接时报 undefined reference」和「编译通过了，运行时说找不到 `.so` / `.dll`」是两类完全不同的问题。本篇把静态库与动态库在**生成、链接、运行**三个阶段的区别讲清，并重点拆解 Linux 的 rpath 机制。

---

## 一、生成阶段的区别

### 1.1 静态库：打包目标文件

```cmake
add_library(mathlib STATIC src/math.cpp)
```

编译出 `math.cpp.obj` 后，由归档器打包成 `libmathlib.a`（Linux/MinGW）或 `mathlib.lib`（MSVC）。库里是**未链接的目标文件集合**，不做符号解析。实测输出：

```text
[3/6] Linking CXX static library mathlib\libmathlib.a
```

### 1.2 动态库：完成一次链接

```cmake
add_library(mathlib SHARED src/math.cpp)
```

链接器会把目标文件和所需依赖链接成 `.so`（Linux）、`.dll`（Windows）或 `.dylib`（macOS）。这要求代码编译为**位置无关代码（PIC）**，CMake 会自动为目标加 `-fPIC`（GCC/Clang）。

Windows 上还需要处理符号导出：默认只有加了 `__declspec(dllexport)` 的函数才会出现在 DLL 导出表里。两种常见做法：

```cmake
# 方式一：一键导出所有符号（简单项目够用，CMake 3.4+）
set_target_properties(mathlib PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

# 方式二：生成导出头文件，用宏精确控制（大型库推荐）
include(GenerateExportHeader)
generate_export_header(mathlib)
target_include_directories(mathlib PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
```

### 1.3 用开关统一切换库类型

很多开源库不写死 `STATIC`/`SHARED`，而是交给用户决定：

```cmake
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)
add_library(mathlib src/math.cpp)
```

用户配置时加 `-DBUILD_SHARED_LIBS=ON` 即生成动态库。注意：**如果显式写了 `STATIC` 或 `SHARED`，这个开关就不起作用**。

---

**静态库与动态库在链接和运行时的差异**：

```mermaid
flowchart TD
    A["源码编译得到 .obj"] --> B{"库类型"}
    B -->|"STATIC 静态库"| C["归档为 .a / .lib"]
    B -->|"SHARED 动态库"| D["链接为 .so / .dll"]
    C --> E["链接可执行文件时复制所需目标文件"]
    E --> F["运行时不依赖库文件"]
    D --> G["可执行文件仅记录对动态库的引用"]
    G --> H["运行时由动态加载器查找并载入"]
```

## 二、使用阶段的区别

| 维度 | 静态库 | 动态库 |
| --- | --- | --- |
| 链接时机 | 链接可执行文件时把代码**复制进去** | 只记录依赖关系，运行时加载 |
| 最终文件 | 单个可执行文件，不依赖库文件 | 可执行文件 + `.so`/`.dll` |
| 符号解析 | 链接期必须全部找齐，顺序敏感 | 库内部依赖在生成 `.so` 时已解析 |
| 升级方式 | 重新编译链接使用方 | 替换动态库文件即可（ABI 兼容前提下） |
| 运行期依赖 | 无 | 必须能找到动态库文件 |
| Windows 链接输入 | `.lib`（静态库本身） | `.lib`（导入库）+ 运行时 `.dll` |

正因为静态库在链接期要把所有符号找齐，才会出现第 08 篇提到的「`PRIVATE` 隐藏头文件，但静态库依赖仍被传递进最终链接行」的现象；动态库则把依赖封装在自己内部，上游通常不需要知道。

### 2.1 动态库版本与 SONAME（Linux）

```cmake
set_target_properties(mathlib PROPERTIES
    VERSION   ${PROJECT_VERSION}         # 文件名 libmathlib.so.1.2.3
    SOVERSION ${PROJECT_VERSION_MAJOR})  # SONAME libmathlib.so.1
```

链接器把 SONAME 写进可执行文件，运行时按 SONAME 找库，所以同一主版本内升级小版本无需重新编译使用方。这对应 `find_package` 的 `SameMajorVersion` 兼容策略。

---

## 三、运行时为什么找不到 `.so`：rpath 机制

编译、链接都成功了，运行却报：

```text
./app: error while loading shared libraries: libmathlib.so.1:
cannot open shared object file: No such file or directory
```

原因是 Linux 动态加载器（`ld.so`）默认只搜索系统库目录（`/lib`、`/usr/lib`）和环境变量 `LD_LIBRARY_PATH`，并不知道你的库装在 `/opt/demo/lib`。

**rpath（run-time search path）** 就是写进可执行文件或共享库里的运行时搜索路径。查看方式：

```bash
readelf -d build/app/demo_app | grep -i -E "rpath|runpath"
ldd build/app/demo_app
```

### 3.1 CMake 中控制 rpath 的关键变量

| 变量 / 属性 | 作用 |
| --- | --- |
| `CMAKE_SKIP_RPATH` | 设为 ON 则完全不写 rpath（不推荐，除非打包成系统包） |
| `CMAKE_SKIP_BUILD_RPATH` | 构建树中的可执行文件不写 rpath |
| `CMAKE_BUILD_WITH_INSTALL_RPATH` | 构建树里就直接使用安装后的 rpath，省去 install 时重写 |
| `CMAKE_INSTALL_RPATH` | 安装后写入的 rpath，如 `"$ORIGIN/../lib"` |
| `CMAKE_INSTALL_RPATH_USE_LINK_PATH` | 把链接时使用的库目录自动追加到安装 rpath |
| 目标属性 `INSTALL_RPATH` / `BUILD_RPATH` | 针对单个目标精细控制 |

### 3.2 `$ORIGIN`：相对可执行文件自身的路径

把库装在 `<prefix>/lib`、可执行装在 `<prefix>/bin` 时，最稳健的写法是：

```cmake
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
# 如果库和可执行文件在同一目录：
# set(CMAKE_INSTALL_RPATH "$ORIGIN")
```

`$ORIGIN` 会被动态加载器展开为「包含该可执行文件的目录」，无论整个 `<prefix>` 被挪到哪里都能找到库。注意在 CMake 字符串里要写成 `"$ORIGIN/../lib"`，不要写成 `\$ORIGIN` 或 `${ORIGIN}`（后者会被当成 CMake 变量展开成空）。

### 3.3 各平台对照

| 平台 | 相对路径写法 | 查看工具 |
| --- | --- | --- |
| Linux | `$ORIGIN/../lib` | `readelf -d`、`ldd` |
| macOS | `@loader_path/../lib`、`@rpath` | `otool -L`、`install_name_tool` |
| Windows | 无 rpath，按「可执行文件所在目录 → 系统目录 → PATH」搜索 DLL | `dumpbin /dependents` |

Windows 下最简单的发布方式：**把 DLL 和 exe 放在同一个目录**（`install(TARGETS ... RUNTIME DESTINATION bin LIBRARY DESTINATION bin)` 把 DLL 也装到 `bin`），或确保 DLL 目录在 PATH 中。

---

**运行时动态库查找顺序（以 Linux 为例）**：

```mermaid
flowchart TD
    A["启动可执行文件"] --> B["检查 DT_RPATH / RUNPATH"]
    B -->|"找到"| G["加载 .so"]
    B -->|"未找到"| C["检查 LD_LIBRARY_PATH"]
    C -->|"找到"| G
    C -->|"未找到"| D["检查 ld.so.cache"]
    D -->|"找到"| G
    D -->|"未找到"| E["检查默认系统目录 /lib /usr/lib"]
    E -->|"找到"| G
    E -->|"未找到"| F["报错：cannot open shared object file"]
```

## 四、动态库发布与查找的最佳实践

```cmake
# 库方：安装到标准布局，并给消费者预留 rpath 提示
set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
install(TARGETS mathlib EXPORT DemoTargets
    RUNTIME DESTINATION bin    # Windows 的 DLL
    LIBRARY DESTINATION lib    # Linux 的 .so、macOS 的 .dylib
    ARCHIVE DESTINATION lib)   # 静态库 / Windows 导入库

# 使用方：如果库放非系统目录，可选地追加搜索路径
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
```

排错顺序：

1. `ldd <可执行文件>`：看哪个库显示 `not found`；
2. `readelf -d <可执行文件> | grep -i runpath`：看 rpath 有没有写对；
3. 临时验证：`LD_LIBRARY_PATH=/path/to/lib ./app`（Linux）或把 DLL 拷到 exe 旁（Windows）；
4. 长期方案：安装时设好 `CMAKE_INSTALL_RPATH` 或使用包管理器。

---

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 运行时报 `cannot open shared object file` | 库不在系统路径且没有正确 rpath | 设 `CMAKE_INSTALL_RPATH "$ORIGIN/../lib"` 或拷贝库到 exe 旁 |
| Windows 编译成功，运行报缺少 DLL | DLL 不在 exe 目录或 PATH | 把 DLL 安装到 `bin`，与 exe 同目录 |
| Windows 动态库里函数链接不上 | 没导出符号 | `WINDOWS_EXPORT_ALL_SYMBOLS ON` 或 `generate_export_header` |
| 共享库加载了错误版本的 `.so` | `LD_LIBRARY_PATH` 或系统目录里存在同名旧库 | 用 `ldd` 确认实际路径，清理冲突 |
| `${ORIGIN}` 展开成空 | 误写成 CMake 变量语法 | 写 `"$ORIGIN/../lib"` |

---

## 下一篇

`find_package` 是怎么找到 `DemoConfig.cmake` 的？Module 模式和 Config 模式有什么本质区别？下一篇把查找链彻底拆开。
