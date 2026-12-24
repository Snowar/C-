# CMake 从零开始（十九）：libcurl 式开源库的开关、依赖与导出

> 标签：`#CMake` `#libcurl` `#开源项目` `#依赖管理`

---

## 本篇目标

读一个成熟开源库的 `CMakeLists.txt`，重点看三件事：**怎么用选项控制编什么、怎么把第三方依赖传给消费者、怎么把目标同时导出到构建树和安装树**。以本机已装的 libcurl 8.21.0 与前面的 `demo` 工程作对照。

---

## 一、选项开关：让使用者决定编什么

开源库通常用 `option()` 暴露构建开关，并用 `CMakeDependentOption` 处理依赖关系：

```cmake
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)
option(BUILD_TESTING "Build tests" ON)
option(BUILD_EXAMPLES "Build examples" OFF)
option(CURL_USE_OPENSSL "Use OpenSSL for TLS" ON)
option(HTTP_ONLY "Disable all protocols except HTTP" OFF)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
```

使用时通过 `-D` 覆盖默认值：

```bash
cmake -S . -B build -G Ninja \
    -DBUILD_SHARED_LIBS=ON \
    -DBUILD_TESTING=OFF \
    -DCURL_USE_OPENSSL=ON
```

开关设计有两个经验：

1. **开关名要有项目前缀**（如 `CURL_USE_OPENSSL`），避免和别的库撞名；
2. **BUILD_SHARED_LIBS 是 CMake 内置约定**，不要另造一个 `BUILD_MY_LIB_SHARED`——所有 `add_library()` 不写 `STATIC`/`SHARED` 时会自动跟随它。

---

## 二、依赖传递：为什么 `find_package(CURL)` 会带出一串库

本机执行 `find_package(CURL CONFIG REQUIRED)` 时，配置日志里出现了 OpenSSL、ZLIB、Brotli、libidn2、libpsl、libssh2、nghttp2、nghttp3、ngtcp2、Zstd 等一长串依赖：

```text
-- Found OpenSSL: C:/Users/dream/msys64/mingw64/lib/libcrypto.dll.a (found suitable version "4.1.1", minimum required is "4")
-- Found ZLIB: C:/Users/dream/msys64/mingw64/lib/libz.dll.a (found suitable version "1.4", minimum required is "1")
-- Checking for modules 'libbrotlidec;libbrotlicommon'
--   Found libbrotlidec, version 1.2.1
-- CURL_CONFIG=C:/Users/dream/msys64/mingw64/lib/cmake/CURL/CURLConfig.cmake
-- CURL::libcurl found
```

对使用者来说却只需要一行：

```cmake
find_package(CURL CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CURL::libcurl)
```

秘密就在 `CURL::libcurl` 这个导入目标的 `INTERFACE_LINK_LIBRARIES` 属性里：库方在安装时把自己依赖的 OpenSSL、ZLIB 等一并写进了接口属性，下游链接时自动递归展开。**这就是第 08 篇属性传递机制在真实开源库里的样子**。

**依赖传递链示意**：

```mermaid
flowchart LR
    A["my_app"] -->|"PRIVATE"| B["CURL::libcurl"]
    B --> C["INTERFACE_INCLUDE_DIRECTORIES"]
    B --> D["INTERFACE_LINK_LIBRARIES"]
    D --> E["OpenSSL::SSL / Crypto"]
    D --> F["ZLIB::ZLIB"]
    D --> G["Brotli / libpsl / nghttp2 ..."]
    E --> H["最终链接行自动包含全部传递依赖"]
    F --> H
    G --> H
```

---

## 三、导出到构建树：不安装也能被同机引用

开源库开发中常见一个需求：**不需要 `cmake --install`，让同一台机器上的另一个构建目录直接 `find_package` 找到刚编好的库**。做法是 `export()` 配合「包注册表」：

```cmake
# 库项目 CMakeLists.txt
add_library(mylib STATIC src/mylib.cpp)
target_include_directories(mylib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

export(TARGETS mylib
    NAMESPACE MyLib::
    FILE "${CMAKE_CURRENT_BINARY_DIR}/MyLibTargets.cmake")

# 把当前构建目录注册进用户级包注册表（CMake 3.15+）
export(PACKAGE MyLib)
```

外部项目直接：

```cmake
find_package(MyLib REQUIRED)   # 从 ~/.cmake/packages/MyLib 找到构建树
target_link_libraries(app PRIVATE MyLib::mylib)
```

这种方式适合本机联调，缺点很明显：**导出文件里写的是构建机绝对路径，不能拿去发布**。

---

## 四、导出到安装树：可发布的完整流程

真正发布给别人的库，要走前面第 10、11 篇的 `install(EXPORT)` 流程。以 `demo` 工程为例，四步缺一不可：

```cmake
# 1. 安装目标并加入导出集合
install(TARGETS mathlib EXPORT DemoTargets
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib)

# 2. 安装公共头文件
install(DIRECTORY mathlib/include/ DESTINATION include)

# 3. 安装导出集合，导入目标统一加命名空间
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

`DemoConfig.cmake.in` 只需两行：

```cmake
@PACKAGE_INIT@
include("${CMAKE_CURRENT_LIST_DIR}/DemoTargets.cmake")
check_required_components(Demo)
```

安装后的目录布局：

```text
<prefix>/
├── bin/demo_app.exe
├── lib/libmathlib.a
├── include/mathlib/math.h
└── lib/cmake/Demo/
    ├── DemoTargets.cmake
    ├── DemoTargets-noconfig.cmake
    ├── DemoConfig.cmake
    └── DemoConfigVersion.cmake
```

消费方配置时指定前缀即可：

```bash
cmake -S consumer -B consumer/build -G Ninja -DCMAKE_PREFIX_PATH=<prefix>
```

**构建树导出 vs 安装树导出**：

```mermaid
flowchart TD
    A["库目标 mylib<br/>PUBLIC 头文件路径用生成器表达式区分"] --> B["export(TARGETS / export(PACKAGE)"]
    A --> C["install(TARGETS ... EXPORT)"]
    B --> D["构建树 MyLibTargets.cmake<br/>含构建机绝对路径"]
    D --> E["本机联调 find_package"]
    C --> F["install(EXPORT NAMESPACE)"]
    F --> G["安装树 MyLibTargets.cmake<br/>相对 _IMPORT_PREFIX"]
    G --> H["DemoConfig.cmake + Version.cmake"]
    H --> I["可发布包，供外部项目 find_package CONFIG"]
```

---

## 五、生成器表达式：一份脚本兼顾构建与安装

第 10 篇埋过一个伏笔，现在可以解释清楚了：

```cmake
target_include_directories(mathlib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
```

| 表达式 | 生效场景 | 展开结果 |
| --- | --- | --- |
| `$<BUILD_INTERFACE:...>` | 用 `add_subdirectory` 或直接引用构建树目标时 | 源码目录的绝对路径 |
| `$<INSTALL_INTERFACE:...>` | 通过 `install(EXPORT)` 生成导入目标时 | 相对于安装前缀的 `include` |

这样**同一份 `CMakeLists.txt` 既服务开发期、又服务安装期**，不会出现「编译时能找到头文件、安装后找不到」或反过来写死安装路径的问题。

---

## 六、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `install(EXPORT)` 报「目标未出现在任何 EXPORT 集合」 | `install(TARGETS)` 忘了写 `EXPORT <名称>` | 给每个要导出的目标补上同一个集合名 |
| 安装后消费方报找不到头文件 | `INTERFACE_INCLUDE_DIRECTORIES` 没有 `$<INSTALL_INTERFACE:>` | 按上面的写法补全两个接口 |
| 构建树导出的包发给别人后路径全错 | 构建树导出含绝对路径 | 发布只能用 `install(EXPORT)` |
| 一个目标同时属于两个 EXPORT 集合 | CMake 禁止同一目标重复导出 | 拆成不同目标，或合并为一个集合 |

---

## 下一篇

第 20 篇用 **Qt6** 演示 `find_package` 的组件查找机制（`COMPONENTS Widgets`），并对整个 20 篇系列做一次总复盘与排错清单。
