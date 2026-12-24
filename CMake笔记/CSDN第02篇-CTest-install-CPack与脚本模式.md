# CMake 从零开始（二）：CTest、install、CPack 与脚本模式

> 标签：`#CMake` `#C++` `#CTest` `#CPack` `#VSCode`
> 环境：Windows / MSYS2 MinGW64 + CMake 4.5.2 + Ninja 1.13.2（同时标注 Linux 差异）
> 配套示例：`demo/`（可直接 clone 复现本文全部输出）

---

## 本篇目标

第 01 篇跑通了「配置 → 生成 → 编译」，但一个能交付的工程还差三件事：**测试、安装、打包**。此外 CMake 还有一种不构建、只跑脚本的模式，常用于安装脚本和自动化任务。本篇把这四块一次跑通，并给出 VSCode 里点按钮做测试的方法。

---

## 一、CTest：把测试接进构建流程

### 1.1 开启测试

在顶层 `CMakeLists.txt` 中加上：

```cmake
include(CTest)
```

它会做两件事：定义 `BUILD_TESTING` 选项（默认 ON），并启用 CTest 支持。因此测试目标可以按开关裁剪：

```cmake
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
```

### 1.2 注册测试用例

`demo/tests/CMakeLists.txt`：

```cmake
add_executable(test_math test_math.cpp)
target_link_libraries(test_math PRIVATE mathlib)
add_test(NAME math_add COMMAND test_math)
```

`add_test` 的基本形式是 `add_test(NAME <名称> COMMAND <命令> [参数...])`。用 `NAME/COMMAND` 签名比旧式的 `add_test(名称 命令)` 更清晰，且 COMMAND 后面可以是可执行目标名——CMake 会自动替换成该目标的绝对路径，不用担心不同生成器下可执行文件放在哪个子目录。

### 1.3 运行测试

```bash
ctest --test-dir demo/build --output-on-failure
```

本机实测输出：

```text
Test project E:/.../demo/build
    Start 1: math_add
1/1 Test #1: math_add .........................   Passed    0.12 sec

100% tests passed out of 1

Total Test time (real) =   0.19 sec
```

等价方式还有 `cmake --build demo/build --target test`（Make 生成器下的 `make test`），但 **`ctest --test-dir` 是与生成器无关的标准做法**，Ninja / VS / Xcode 都通用。

常用参数：

| 参数 | 用途 |
| --- | --- |
| `--output-on-failure` | 只打印失败用例的输出，排查时很省事 |
| `-R <正则>` | 只跑名字匹配的用例 |
| `-E <正则>` | 排除匹配的用例 |
| `-j N` | 并行跑 N 个测试 |
| `--repeat until-fail:N` | 重复跑直到失败，抓偶发 bug |

### 1.4 在 VSCode 里跑

装了 CMake Tools 后，状态栏的「测试」图标（或命令面板 `CMake: Run Tests`）就会调用 `ctest`；第 01 篇的 `CMakePresets.json` 已经配好 `testPresets`，点一下即可。要让失败时自动打印日志，保留 preset 里的 `"output": { "outputOnFailure": true }`。

---

**CTest 的工作流程**：

```mermaid
flowchart LR
    A["enable_testing"] --> B["add_test 注册用例"]
    B --> C["生成 CTestTestfile.cmake"]
    C --> D["ctest --output-on-failure"]
    D --> E{"全部通过?"}
    E -->|"是"| F["测试成功"]
    E -->|"否"| G["打印失败用例输出"]
```

## 二、install：定义安装规则

### 2.1 什么会被安装

`demo/CMakeLists.txt` 中的安装规则：

```cmake
install(TARGETS demo_app mathlib EXPORT DemoTargets
    RUNTIME DESTINATION bin      # 可执行程序、DLL
    LIBRARY DESTINATION lib      # .so / .dylib
    ARCHIVE DESTINATION lib)     # .a / .lib
install(DIRECTORY mathlib/include/ DESTINATION include)
```

`install(TARGETS ...)` 的关键在于按「工件类型」分目录，而不是按平台写 if：

| 关键字 | 对应的产物 |
| --- | --- |
| `RUNTIME` | 可执行文件、Windows 上的 DLL |
| `LIBRARY` | Linux/macOS 上的动态库 `.so` / `.dylib` |
| `ARCHIVE` | 静态库 `.a`、Windows 导入库 `.lib` |
| `FILE_SET` | CMake 3.23+ 推荐的头文件安装方式（`target_sources(... FILE_SET ...)`） |
| `EXPORT` | 把目标加入导出集合，供下游 `find_package` 使用（第 10、11 篇展开） |

`install(DIRECTORY src/ DESTINATION dst)` 末尾带斜杠表示「把 src 目录里的内容」装到 dst，不带斜杠则会把 src 目录本身也装进去，这个细节很容易踩坑。

### 2.2 执行安装

```bash
cmake --install demo/build --prefix demo/install_out
```

本机实测输出：

```text
-- Install configuration: ""
-- Installing: .../demo/install_out/bin/demo_app.exe
-- Installing: .../demo/install_out/lib/libmathlib.a
-- Installing: .../demo/install_out/include
-- Installing: .../demo/install_out/include/mathlib
-- Installing: .../demo/install_out/include/mathlib/math.h
-- Installing: .../demo/install_out/lib/cmake/Demo/DemoTargets.cmake
-- Installing: .../demo/install_out/lib/cmake/Demo/DemoTargets-noconfig.cmake
-- Installing: .../demo/install_out/lib/cmake/Demo/DemoConfig.cmake
-- Installing: .../demo/install_out/lib/cmake/Demo/DemoConfigVersion.cmake
```

几个要点：

- `--prefix` 指定安装根目录，等价于配置时设置 `CMAKE_INSTALL_PREFIX`。**用 `--prefix` 可以在不重新配置的情况下把同一份构建产物装到不同位置**，做测试包时非常方便。
- Linux 上默认 prefix 是 `/usr/local`，写系统目录通常需要 `sudo cmake --install build`；Windows 上一般装到自定义目录或用 `--prefix`。
- 安装时会额外生成 `install_manifest.txt`，逐行记录本次安装的每个文件绝对路径，卸载时可按它删除。
- 单配置生成器（Ninja / Make）下 `-- Install configuration: ""` 显示为空是正常的；多配置生成器（Visual Studio）需要加 `--config Debug/Release`。

---

## 三、CPack：把安装结果打成包

### 3.1 基本配置

在顶层 `CMakeLists.txt` 末尾加：

```cmake
set(CPACK_PACKAGE_NAME "Demo")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_GENERATOR "ZIP")
include(CPack)
```

`include(CPack)` 会根据已声明的 `install()` 规则在构建目录生成 `CPackConfig.cmake` 与 `CPackSourceConfig.cmake`。

### 3.2 打包

```bash
cd demo/build
cpack -G ZIP
```

本机实测输出：

```text
CPack: Create package using ZIP
CPack: Install projects
CPack: - Install project: Demo []
CPack: Create package
CPack: - package: .../demo/build/Demo-1.2.3-win64.zip generated.
```

注意输出里那句 **Install project**：CPack 并不是把构建目录直接压缩，而是**先按 `install()` 规则把文件装到一个暂存目录，再对这个暂存目录打包**。所以没写 `install()` 规则时，打出来的包会是空的。

`CPACK_GENERATOR` 常用取值：`ZIP`、`TGZ`、`NSIS`（Windows 安装包）、`DEB` / `RPM`（Linux 包）、`7Z`。也可以一次给多个，如 `set(CPACK_GENERATOR "ZIP;NSIS")`。

### 3.3 一个典型权限坑

Linux 下如果先用 `sudo make install`，再用普通用户跑 `cpack`，可能遇到：

```text
CMake Error at .../build/cmake_install.cmake:69 (file):
  file failed to open for writing (Permission denied):
    .../build/install_manifest.txt
```

原因是 root 生成的 `install_manifest.txt` 普通用户改不了，而 cpack 内部会执行 `cmake_install.cmake`。解决方式：不要用 sudo 污染构建目录，改用 `cmake --install build --prefix /tmp/demo_install`，或者修正该文件属主。

---

**从配置到打包的阶段划分**：

```mermaid
flowchart TD
    A["配置阶段 cmake"] --> B["生成构建系统"]
    B --> C["构建阶段 cmake --build"]
    C --> D["产物：可执行程序 / 库"]
    D --> E["安装阶段 cmake --install"]
    E --> F["prefix 目录：bin / lib / include"]
    F --> G["打包阶段 cpack"]
    G --> H["ZIP / NSIS 安装包"]
    I["脚本模式 cmake -P"] -.-> J["直接执行 .cmake 脚本<br/>不读取 CMakeLists.txt"]
```

## 四、脚本模式：cmake -P

### 4.1 什么时候用

```bash
cmake -P demo/scripts/hello.cmake
```

脚本模式下 CMake **不生成构建系统、不做编译器探测、不写 CMakeCache.txt**，只按顺序解释执行 `.cmake` 文件。它常用于：

- 环境检查、生成配置文件（configure_file）
- 文件批量拷贝、删除、打包部署
- 项目里的 `install` 规则底层执行（Makefile 的 `install` 目标就是调用 `${CMAKE_COMMAND} -P cmake_install.cmake`）

`demo/scripts/hello.cmake`：

```cmake
message(STATUS "Script mode: CMAKE_SOURCE_DIR = ${CMAKE_SOURCE_DIR}")
file(WRITE "${CMAKE_CURRENT_LIST_DIR}/script_output.txt" "generated by cmake -P\n")
message(STATUS "Script done.")
```

本机实测输出：

```text
-- Script mode: CMAKE_SOURCE_DIR = E:/workbuddy for work/2026-12-24-11-33-59
-- Script done.
```

注意脚本模式下 `CMAKE_SOURCE_DIR` 是当前工作目录，而不是脚本所在目录；脚本自身路径要用 `CMAKE_CURRENT_LIST_DIR` 获取——这是一个高频混淆点。

### 4.2 cmake -E：跨平台命令行工具

`cmake -E` 提供一组不依赖操作系统的基础命令，在跨平台脚本里用来替代 `cp`/`mkdir`/`rm`/`echo`：

```bash
cmake -E echo "hello"
cmake -E make_directory out
cmake -E copy_if_different a.txt out/a.txt
cmake -E remove_directory out
cmake -E capabilities          # 查看本机支持的能力
```

---

## 五、本篇小结

| 需求 | 配置 | 执行 |
| --- | --- | --- |
| 跑单元测试 | `include(CTest)` + `add_test` | `ctest --test-dir build --output-on-failure` |
| 安装到指定目录 | `install(TARGETS/DIRECTORY ...)` | `cmake --install build --prefix <dir>` |
| 生成发布包 | `set(CPACK_GENERATOR ...)` + `include(CPack)` | `cpack -G ZIP`（在 build 下） |
| 跑独立脚本 | 无 | `cmake -P file.cmake` |

**下一篇**回到配置阶段本身，拆解 `cmake_minimum_required` 背后的 policy 机制、`project()` 的 `VERSION` 与 `LANGUAGES`，以及 CMake 探测 C/C++ 编译器的完整过程。
