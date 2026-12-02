# 嵌入式系统实验仓库

**西昌学院 · 计算与智能学院 · 电子信息工程 · 24 电信 1 班**

| 项目 | 信息 |
| --- | --- |
| 姓名 | 汪传贵 |
| 学号 | 2411020054 |
| 班级 | 24 电信 1 班（1 班） |
| 专业 | 电子信息工程 |
| 课程 | 嵌入式系统 |
| 学年学期 | 2026-2027（一） |

> 仓库名称：`xcc-embed-202401-2411020054`　仓库可见性：**Public**

## 一、仓库说明

本仓库用于存放《嵌入式系统》课程各次实验的**工程源码、实验文档和现象截图**。

按照课程要求，所有实验统一放在这一个公开仓库内，每个实验一个 `labXX_名称` 子文件夹，
不新建多个仓库，也不删除旧实验文件夹。

## 二、目录结构

```text
xcc-embed-202401-2411020054/
├── README.md              # 本文件：姓名、班级、学号 + 课程实验总说明
├── .gitignore             # 过滤 Keil / STM32CubeIDE 编译中间产物
├── lab01_led/             # 实验一：LED 流水灯
│   ├── README.md          # 实验说明与结果记录
│   ├── Core/              # 用户代码（main.c、gpio.c 等）
│   ├── Drivers/           # CMSIS + STM32F4xx HAL 驱动库
│   ├── Startup/           # 启动文件（GCC 版，CubeIDE 用）
│   ├── MDK-ARM/           # Keil5 工程（.uvprojx + ARM 启动文件）
│   ├── docs/              # 时序图与辅助脚本
│   └── screenshots/       # 现象截图
├── lab02_matrixkey/       # 实验二：3×4 矩阵键盘
│   └── ...（结构同 lab01_led）
├── 08-10_02_PWM_BreathingLED/        # 实验三：PWM 调光与按键控制呼吸灯
│   └── ...（结构同上）
└── 1103_UART_Mobile_Web/               # 实验四：串口上报与上位机网页监测（USART1 + HTTP 服务）
    └── ...（结构同上，另含 上位机/ Tests/ Tools/）
```

## 三、实验进度

| 实验 | 内容 | 状态 | 目录 |
| --- | --- | --- | --- |
| 实验一 | LED 流水灯 | 已完成 | [`lab01_led`](lab01_led/) |
| 实验二 | 3×4 矩阵键盘 | 已完成 | [`lab02_matrixkey`](lab02_matrixkey/) |
| 实验三 | PWM 调光与按键控制呼吸灯 | 已完成 | [`08-10_02_PWM_BreathingLED`](08-10_02_PWM_BreathingLED/) |
| 实验四 | 串口上报与上位机网页监测 | 已完成 | [`1103_UART_Mobile_Web`](1103_UART_Mobile_Web/) |

## 四、单个实验文件夹的内容约定

每个 `labXX_名称` 文件夹是一个**完整工程**，同时提供两套 IDE 的工程文件：

- Keil MDK 5：双击 `MDK-ARM/xxx.uvprojx` 直接编译下载；
- STM32CubeIDE：以 `.ioc` + `.cproject` 导入后编译下载（`MDK-ARM` 目录已在 `.cproject` 中排除，不会参与 CubeIDE 构建）。

除此之外固定包含：

| 路径 | 存放内容 |
| --- | --- |
| `README.md` | 实验目的、原理、关键代码、实验结果与总结 |
| `Core/`、`Drivers/`、`Startup/` | 工程源码与 HAL 驱动库 |
| `MDK-ARM/` | Keil5 工程（`.uvprojx`、ARM 启动文件、工程说明） |
| `screenshots/` | 开发板运行现象截图 |
| `docs/` | 时序图、辅助脚本等补充材料 |

## 五、提交规范

- 每完成**一个完整实验**，执行一次 `push` 推送到本公开仓库；
- 实验调试过程中允许在本地多次 `commit` 存档，但不必每次修改都立即推送；
- `commit` 摘要采用 `labXX：做了什么` 的格式，例如：

  ```text
  lab01：完成 GPIO 初始化
  lab01：实现 500ms 间隔 LED 闪烁
  lab01：LED 点灯实验完整完成
  ```

- 编译产物（`*.axf`、`*.hex`、`build/`、`Debug/` 等）由 `.gitignore` 过滤，不提交到仓库。

## 六、开发环境

| 项目 | 说明 |
| --- | --- |
| 开发板 | 课程实验开发板 |
| 集成开发环境 | Keil MDK 5 / STM32CubeIDE |
| 版本管理 | Git + GitHub（主分支 `main`） |

编译中间文件与产物均已通过 `.gitignore` 排除，仓库中只保留可复现的工程源码、文档与截图。

## 七、提交记录

每次实验完成后，在 GitHub 仓库的 `Commits` 页面可以看到对应的开发过程记录。
