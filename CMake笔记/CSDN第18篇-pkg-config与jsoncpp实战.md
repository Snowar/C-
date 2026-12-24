# CMake 从零开始（十八）：接入只提供 pkg-config 的库（jsoncpp 实战）

> 标签：`#CMake` `#jsoncpp` `#pkg-config` `#C++`

---

## 本篇目标

并不是每个 C/C++ 库都随安装提供 `XXXConfig.cmake`。类 Unix 生态里大量库只提供 `xxx.pc` 描述文件，由 `pkg-config` 工具读出头文件与链接参数。本篇讲怎么用 CMake 的 `PkgConfig` 模块把它们包装成**导入目标**，以及和原生 Config 模式怎么选。

---

## 一、pkg-config 是什么

`.pc` 文件是一个纯文本描述文件，记录库的头文件目录、库目录、链接参数与版本：

```text
# pkg-config --cflags --libs jsoncpp 的真实输出（本机 MSYS2 MinGW64）
-IC:/Users/dream/msys64/mingw64/bin/../include -LC:/Users/dream/msys64/mingw64/bin/../lib -ljsoncpp
```

常用命令：

```bash
pkg-config --modversion jsoncpp     # 查版本：1.9.8
pkg-config --cflags jsoncpp         # 查编译参数：-I...
pkg-config --libs jsoncpp           # 查链接参数：-L... -ljsoncpp
pkg-config --list-all               # 列出所有可用包
```

它的短板是只输出**字符串参数**，不带依赖传递关系，也不区分构建/安装接口。CMake 的 `FindPkgConfig` 模块正是为了把它桥接到目标体系。

---

## 二、现代写法：IMPORTED_TARGET

```cmake
cmake_minimum_required(VERSION 3.18)
project(JsonDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)

add_executable(json_demo main.cpp)
target_link_libraries(json_demo PRIVATE PkgConfig::JSONCPP)
```

关键点：

- `REQUIRED`：找不到就配置失败，避免后面报一堆莫名其妙的编译错误；
- `IMPORTED_TARGET`：自动生成导入目标 `PkgConfig::<前缀>`（这里是 `PkgConfig::JSONCPP`），把 `.pc` 里的 `-I` / `-L` / `-l` 转成目标的 `INTERFACE_*` 属性；
- `target_link_libraries` 只需要写目标名，**不用手动拼 `${JSONCPP_INCLUDE_DIRS}` 和 `${JSONCPP_LIBRARIES}`**。

老式写法对比：

```cmake
# 不推荐：手动拼变量，容易漏掉编译宏、链接目录或传递依赖
pkg_check_modules(JSONCPP REQUIRED jsoncpp)
target_include_directories(json_demo PRIVATE ${JSONCPP_INCLUDE_DIRS})
target_link_directories(json_demo PRIVATE ${JSONCPP_LIBRARY_DIRS})
target_link_libraries(json_demo PRIVATE ${JSONCPP_LIBRARIES})
target_compile_options(json_demo PRIVATE ${JSONCPP_CFLAGS_OTHER})
```

**从 `.pc` 到导入目标的转换过程**：

```mermaid
flowchart LR
    A["jsoncpp.pc"] --> B["pkg-config 工具"]
    B --> C["FindPkgConfig 模块"]
    C -->|"IMPORTED_TARGET"| D["导入目标 PkgConfig::JSONCPP"]
    D --> E["INTERFACE_INCLUDE_DIRECTORIES"]
    D --> F["INTERFACE_LINK_LIBRARIES / IMPORTED_LOCATION"]
    D --> G["INTERFACE_COMPILE_OPTIONS"]
    E --> H["target_link_libraries 一行接入"]
    F --> H
    G --> H
```

---

## 三、本机实测：jsoncpp 1.9.8

`main.cpp`：

```cpp
#include <json/json.h>
#include <iostream>

int main() {
    Json::Value root;
    root["hello"] = "cmake";
    root["version"] = 1;
    std::cout << root.toStyledString();
    return 0;
}
```

配置与构建：

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/json_demo.exe
```

真实输出：

```text
-- JSONCPP_VERSION=1.9.8
-- JSONCPP_LIBRARIES=jsoncpp
-- Configuring done
-- Generating done
{
	"hello" : "cmake",
	"version" : 1
}
```

在 `compile_commands.json` 里可以看到 `-I` 参数确实由 `PkgConfig::JSONCPP` 自动带上了，源码里不需要写任何硬编码路径。

---

## 四、有原生 Config 时优先用 Config 模式

本机同时安装了 jsoncpp 的 CMake 配置文件：

```text
C:/Users/dream/msys64/mingw64/lib/cmake/jsoncpp/jsoncppConfig.cmake
```

这时更推荐直接用 Config 模式，因为库方自己维护的依赖与目标定义更准确：

```cmake
find_package(jsoncpp CONFIG REQUIRED)
target_link_libraries(json_demo PRIVATE JsonCpp::JsonCpp)
```

实测确认：

```text
-- jsoncpp_CONFIG=C:/Users/dream/msys64/mingw64/lib/cmake/jsoncpp/jsoncppConfig.cmake
-- JsonCpp::JsonCpp found
```

**两种接入方式的选择路径**：

```mermaid
flowchart TD
    A["要接入第三方库"] --> B{"有 XXXConfig.cmake ?"}
    B -->|"有"| C["find_package XXX CONFIG REQUIRED<br/>链接库方导入目标"]
    B -->|"没有"| D{"有 xxx.pc 文件 ?"}
    D -->|"有"| E["find_package PkgConfig<br/>pkg_check_modules IMPORTED_TARGET"]
    D -->|"都没有"| F["find_package MODULE<br/>或 FetchContent 拉源码"]
    C --> G["target_link_libraries 一行接入"]
    E --> G
    F --> G
```

---

## 五、常见坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `PkgConfig not found` | 未安装 pkg-config，或不在 PATH | MinGW 下装 `mingw-w64-x86_64-pkgconf`，确认 `pkg-config --version` 可用 |
| 找到了包但编译报找不到头文件 | `.pc` 的 `Cflags` 路径有误，或跨环境混用了 MSYS2 / MSVC | 用 `pkg-config --cflags <pkg>` 核对路径；不要混用不同工具链的库 |
| Windows 上 `.pc` 路径带转义问题 | 部分库生成的 `.pc` 未适配 MinGW | 优先用该库的 Config 文件，或 `set(PKG_CONFIG_USE_CMAKE_PREFIX_PATH ON)` |
| 静态链接时缺传递依赖 | `.pc` 的 `Libs.private` 未展开 | `pkg_check_modules` 加 `STATIC` 选项，或改用原生 Config 模式 |

---

## 下一篇

第 19 篇以 **libcurl** 为样本，拆解一个大型开源库的 CMake 工程是怎么组织开关、依赖传递、构建树导出与安装发布的。
