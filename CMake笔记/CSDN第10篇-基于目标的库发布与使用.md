# CMake 从零开始（十）：基于目标的库发布与使用全流程

> 标签：`#CMake` `#C++` `#find_package` `#现代CMake`
> 配套示例：`demo/`（库提供方）+ `consumer/`（使用方），均已本机实测通过

---

## 本篇目标

前面都是「自己建、自己用」。这一篇解决一个更实际的问题：**我把库装到本机某个目录后，另一个工程怎么才能只写两行 `find_package` + `target_link_libraries` 就直接用上？**

答案是现代 CMake 的标准发布链路：**安装产物 → 导出目标 → 提供 Config 文件 → 下游 `find_package(CONFIG)`**。

---

## 一、全链路总览

```text
库提供方（demo）
  1. install(TARGETS ... EXPORT DemoTargets)   安装库与可执行文件，并标记导出集合
  2. install(DIRECTORY include/ ...)           安装公共头文件
  3. install(EXPORT DemoTargets ...)           生成 DemoTargets.cmake（创建导入目标）
  4. configure_package_config_file(...)       生成 DemoConfig.cmake（包入口）
  5. write_basic_package_version_file(...)    生成 DemoConfigVersion.cmake（版本匹配）
                      │
                      ▼  cmake --install build --prefix <prefix>
  <prefix>/
  ├── bin/demo_app.exe
  ├── lib/libmathlib.a
  ├── include/mathlib/math.h
  └── lib/cmake/Demo/
      ├── DemoTargets.cmake
      ├── DemoTargets-noconfig.cmake
      ├── DemoConfig.cmake
      └── DemoConfigVersion.cmake
                      │
                      ▼  -DCMAKE_PREFIX_PATH=<prefix>
使用方（consumer）
  find_package(Demo 1.2 CONFIG REQUIRED)
  target_link_libraries(consumer PRIVATE Demo::mathlib)
```

下游不需要知道库文件叫什么、放在哪个子目录、头文件在哪——**这些全部封装在导出的导入目标 `Demo::mathlib` 里**。这就是「基于目标的库发布」相比老式 `FindXXX.cmake`（手动 `find_path` + `find_library` + 拼接变量）的压倒性优势。

---

**提供方安装与消费方引用的完整时序**：

```mermaid
sequenceDiagram
    participant P as 库提供方 demo
    participant I as 安装前缀 prefix
    participant C as 使用方 consumer
    P->>I: install(TARGETS mathlib EXPORT DemoTargets)
    P->>I: install(DIRECTORY include/)
    P->>I: install(EXPORT DemoTargets NAMESPACE Demo::)
    P->>I: configure_package_config_file 生成 DemoConfig.cmake
    C->>I: find_package(Demo 1.2 CONFIG REQUIRED)
    I-->>C: 加载 DemoConfig.cmake 与 DemoTargets.cmake
    C->>C: 得到导入目标 Demo::mathlib
    C->>C: target_link_libraries(consumer PRIVATE Demo::mathlib)
```

## 二、提供方：完整的 `demo/CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.18)
project(Demo VERSION 1.2.3 LANGUAGES CXX)

include(CTest)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(mathlib)
add_subdirectory(app)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# 1. 安装目标并加入导出集合 DemoTargets
install(TARGETS demo_app mathlib EXPORT DemoTargets
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib)

# 2. 安装公共头文件
install(DIRECTORY mathlib/include/ DESTINATION include)

# 3. 安装导出集合，导入目标统一加 Demo:: 命名空间
install(EXPORT DemoTargets
    FILE DemoTargets.cmake
    NAMESPACE Demo::
    DESTINATION lib/cmake/Demo)

# 4. 生成 Config 与版本文件
include(CMakePackageConfigHelpers)
configure_package_config_file(
    cmake/DemoConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/DemoConfig.cmake"
    INSTALL_DESTINATION lib/cmake/Demo)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/DemoConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/DemoConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/DemoConfigVersion.cmake"
    DESTINATION lib/cmake/Demo)
```

`cmake/DemoConfig.cmake.in` 模板：

```cmake
@PACKAGE_INIT@

include("${CMAKE_CURRENT_LIST_DIR}/DemoTargets.cmake")
check_required_components(Demo)
```

- `@PACKAGE_INIT@` 由 `configure_package_config_file()` 展开，注入 `PACKAGE_PREFIX_DIR` 计算、`set_and_check`、`check_required_components` 等辅助宏；
- `check_required_components(Demo)` 配合组件化 `find_package(Demo COMPONENTS xxx)` 使用；
- `write_basic_package_version_file` 的 `SameMajorVersion` 表示主版本号相同才视为兼容（1.2 可以被 1.5 满足，2.0 不行）。

### 2.1 头文件路径为什么要配 `$<INSTALL_INTERFACE:include>`

回看 `demo/mathlib/CMakeLists.txt`：

```cmake
target_include_directories(mathlib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>)
```

导出到 `DemoTargets.cmake` 后，生成的是：

```cmake
set_target_properties(Demo::mathlib PROPERTIES
  INTERFACE_COMPILE_FEATURES "cxx_std_17"
  INTERFACE_INCLUDE_DIRECTORIES "${_IMPORT_PREFIX}/include"
)
```

`_IMPORT_PREFIX` 由 CMake 根据 `DemoTargets.cmake` 所在位置（`<prefix>/lib/cmake/Demo`）向上推算 4 级得到安装根目录，于是下游自动拿到 `<prefix>/include`。**如果当初没写 `$<INSTALL_INTERFACE:include>`，下游就会报找不到 `mathlib/math.h`。**

---

## 三、安装实测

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

---

## 四、使用方：`consumer/CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.18)
project(Consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Demo 1.2 CONFIG REQUIRED)

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE Demo::mathlib)
```

`consumer/main.cpp`：

```cpp
#include <iostream>
#include "mathlib/math.h"

int main() {
    std::cout << "consumer: 10 - 4 = " << mathlib::sub(10, 4) << std::endl;
    return 0;
}
```

配置时告诉 CMake 去哪找 `DemoConfig.cmake`：

```bash
cmake -S consumer -B consumer/build -G Ninja \
      -DCMAKE_PREFIX_PATH="E:/.../demo/install_out"
cmake --build consumer/build
./consumer/build/consumer.exe
```

实测输出：

```text
-- Configuring done (2.3s)
-- Generating done (0.1s)
-- Build files have been written to: .../consumer/build
[1/2] Building CXX object CMakeFiles/consumer.dir/main.cpp.obj
[2/2] Linking CXX executable consumer.exe
consumer: 10 - 4 = 6
```

注意 `consumer` 里**没有写任何 `-I`、没有写库路径、没有写 `libmathlib.a`**，却成功编译链接并运行——全靠 `Demo::mathlib` 这个导入目标携带的接口属性。

---

## 五、这套机制为什么是「现代 CMake」的标志

| 老式做法 | 现代目标式做法 |
| --- | --- |
| `find_path(MATH_INCLUDE_DIR math.h)` | `find_package(Demo CONFIG REQUIRED)` |
| `find_library(MATH_LIBRARY math)` | 自动创建 `Demo::mathlib` |
| `include_directories(${MATH_INCLUDE_DIR})` | 接口属性随目标传递 |
| `target_link_libraries(app ${MATH_LIBRARY})` | `target_link_libraries(app PRIVATE Demo::mathlib)` |
| 库升级后头文件位置变化，所有下游都要改 | 只改库方的 `INSTALL_INTERFACE`，下游无感 |

---

## 六、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `Could not find a package configuration file provided by "Demo"` | `CMAKE_PREFIX_PATH` 没指对，或 Config 文件装得太深 | 指到含 `lib/cmake/Demo/DemoConfig.cmake` 的根目录；也可直接设 `Demo_DIR` |
| 找到包了但报头文件找不到 | 库方漏了 `$<INSTALL_INTERFACE:...>` | 补上并重新安装 |
| `install(EXPORT)` 报 `includes target which requires target ... that is not in any export set` | 导出集合里漏了被依赖的目标 | 把相关目标加入同一个 `EXPORT` 集合 |
| 版本不匹配 | `find_package(Demo 2.0)` 但装的是 1.2.3 | 调整版本要求或 `COMPATIBILITY` 策略 |

---

## 下一篇

`DemoTargets.cmake` 到底是怎么生成的？`export(TARGETS)` 和 `install(EXPORT)` 有什么区别？下一篇把导出机制的细节拆开看。
