# CMake 学习路线与 CSDN 连载总览

> 起点：2026-12-24 ｜ 目标：面向 C++ 后端开发实习，建立可写进简历、经得住面试追问的工程化构建能力
> 本机已验证环境：MSYS2 MinGW64（g++ 16.2.0，默认 C++17）· CMake 4.5.2 · Ninja 1.13.2 · GNU Make 4.4.1 · VSCode 1.x（CMake Tools 1.25.10 + C/C++ 1.35.6）· Qt 6.12.1
> 对照环境：Ubuntu + CMake 3.28.3（本系列最低要求 3.18）；4.x 与 3.x 的差异已在第 01 篇说明

---

## 一、知识主线

这份连载不按「命令词典」罗列，而是沿着现代 CMake 的真正主轴推进：

```text
从手工构建的痛点出发
   → 会用三大命令行工具跑通「配置 / 生成 / 编译 / 测试 / 安装 / 打包」
   → 掌握三大核心：目标（Target）+ 属性（Property）+ API
   → 吃透属性传递机制（PRIVATE / INTERFACE / PUBLIC）
   → 学会库的导出安装与 find_package 依赖查找
   → 补齐 CMake 脚本语法
   → 拆解真实开源工程的 CMakeLists.txt
```

核心锚点：**目标 + 属性 + API + 属性传递机制 = 现代 CMake 构建系统的核心**，可类比面向对象里的「类 + 成员属性 + 成员函数」。后面所有命令都是围绕这条主线展开的。

---

## 二、20 篇连载总目录

全部成稿放在 `cmake-learning/` 目录下，按文件名顺序发布即可。

| 篇号 | 文件 | 主题 | 核心内容 |
| --- | --- | --- | --- |
| 01 | `CSDN第01篇-CMake从零开始.md` | 为什么需要 CMake、安装、三大工具、Hello World 与 VSCode 全流程 | 两个构建难题、模具类比、核心功能、三步构建、CMakeCache、VSCode 预设/调试配置 |
| 02 | `CSDN第02篇-CTest-install-CPack与脚本模式.md` | CTest、`install`、`CPack`、`cmake -P` | `include(CTest)`、`add_test`、`install`、打包与 `install_manifest.txt` 权限坑、脚本模式 |
| 03 | `CSDN第03篇-cmake_minimum_required与project.md` | 版本策略、工程声明与编译器探测 | policy 机制、`VERSION`/`SOVERSION`/`LANGUAGES`、ABI 探测与 `CMakeCXXCompiler.cmake` |
| 04 | `CSDN第04篇-include-install与add_executable.md` | 三个基础命令的正确用法 | 模块包含、安装规则、可执行目标与输出目录 |
| 05 | `CSDN第05篇-静态库与构建目录.md` | `my_math` 静态库与源外构建 | `add_library(STATIC)`、源码树/构建树、产物路径 |
| 06 | `CSDN第06篇-现代CMake三大核心.md` | 目标、属性、API | Target 分类表、Property 分类、`add_library` 库类型、面向对象类比 |
| 07 | `CSDN第07篇-target_include_directories与target_link_libraries.md` | 头文件路径与链接依赖 | 三个作用域前置认知、`PRIVATE`/`PUBLIC` 基本写法、调试编译命令 |
| 08 | `CSDN第08篇-属性传递机制.md` | `PRIVATE`/`INTERFACE`/`PUBLIC` 深度解析 | 依赖链属性推导、传递规则表、常见误用与面试问法 |
| 09 | `CSDN第09篇-add_subdirectory与库输出路径.md` | 多目录工程组织 | 子目录作用域、`PROJECT_SOURCE_DIR` vs `CMAKE_CURRENT_SOURCE_DIR`、库输出路径定位 |
| 10 | `CSDN第10篇-基于目标的库发布与使用.md` | 现代库发布全流程 | 装头文件/库/Config、定义导入目标、下游 `find_package(CONFIG)` 全链路 |
| 11 | `CSDN第11篇-export与install-EXPORT.md` | 导出目标给下游 | `export(TARGETS)` vs `install(EXPORT)`、`EXPORT_NAME`/`NAMESPACE` |
| 12 | `CSDN第12篇-静态库动态库与rpath.md` | 库类型差异与运行时查找 | 静态/动态库生成与使用差别、Linux rpath、`$ORIGIN` |
| 13 | `CSDN第13篇-find_package的两种模式.md` | Module 模式与 Config 模式 | 查找顺序、路径变量、结果变量、`CONFIG` 强制模式 |
| 14 | `CSDN第14篇-message与三种变量.md` | `message` 与变量体系 | 日志级别、普通/缓存/环境变量、函数与目录作用域、`PARENT_SCOPE` |
| 15 | `CSDN第15篇-if表达式与变量引用.md` | 条件判断 | 真值表、文件/数字/字符串比较、CMP0054、`${}` 与 `$CACHE{}` |
| 16 | `CSDN第16篇-foreach与函数.md` | 循环与自定义函数 | `foreach` 各种形态、`break`/`continue`、`function`/`macro` |
| 17 | `CSDN第17篇-开源工程环境检测与变量定义.md` | 编译器探测与 Check 模块 | 平台/编译器变量、`CheckCXXCompilerFlag`、`CheckIncludeFile`、项目变量组织 |
| 18 | `CSDN第18篇-功能开关集成测试与pkg-config.md` | 开源工程配置化 | `option`、`BUILD_TESTING`、`.pc` 文件与 `pkg_check_modules` |
| 19 | `CSDN第19篇-开源工程安装与导出实战.md` | 完整发布链路拆解 | 安装头文件/文档/pkg-config、`export`、`install(EXPORT)` 与 Config 文件 |
| 20 | `CSDN第20篇-Qt组件查找与全系列总结.md` | Qt 组件查找与复盘 | `find_package(Qt6/Qt5 COMPONENTS ...)`、组件 Config 链、导入目标、简历表达 |

---

## 三、发布建议

- 专栏名建议：**CMake 从零到开源项目实战**
- 固定标签：`#CMake` `#C++` `#构建工具` `#工程化` `#VSCode`
- 每篇结构：概念拆解 → 最小可运行示例 → 本机实测输出 → 常见坑 → 下篇预告
- 本机 Windows/MinGW64/Ninja 实测与 Linux/Makefile 的差异，在各篇对应位置注明，避免读者照抄命令踩坑
- 配一份 Git 仓库放示例工程，文末贴仓库链接方便读者 clone 复现

---

## 四、配套目录

```text
cmake-learning/
├── CMake学习路线与CSDN更新计划.md      # 本文件
├── CSDN第01篇-...md ～ CSDN第20篇-...md # 20 篇可直接发布的成稿
└── day01/                              # 第 01 篇实测工程
    ├── CMakeLists.txt
    ├── main.cpp
    └── build/                          # 构建产物，加入 .gitignore
```
