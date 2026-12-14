# 多品牌学习型空调遥控器

用两节 7 号电池供电，同一颗红外灯既能控制空调，也能接收原遥控器的指令。硬件 V1.8 使用 STM32F051C8T6 和 128×64 液晶屏。当前固件 **AC-F051/1.3-IR3** 提供 21 个可试发的空调配置、4 个设备档案和 64 个共享学习槽。

## 拿到遥控器，先做什么

- **日常调温、改风速**　按 MENU → 匹配协议，选品牌和型号，用 POWER 试发，设备响应后按 OK 保存。[按键与匹配指南](遥控器用户手册.md)
- **复制一条原遥控器指令**　按 LEARN/BACK 选空槽，按 OK，等约 1 秒，让原遥控器对准本机顶端发一次。采集成功就保存，再按 OK 试发。以后按 SCENE 调用。[图解 IR3 通用学习](docs/IR3红外学习说明.md)

> **升级提醒**　普通学习只录一次，成功后会直接覆盖所选槽。先确认屏幕显示“空槽”。IR3 新录的波形按实测时序回放，旧槽保留兼容处理。

[下载固件](firmware-f051/build/remote.bin) · [构建和烧录](firmware-f051/使用说明.md) · [Keil 工程](AirRemote-F051.uvprojx)

## 接手项目

软件和硬件从 [全系统交接](docs/全系统交接.md) 开始。制作 3D 打印外壳时，使用 [V1.8 定位尺寸与装配说明](docs/外壳建模与装配.md) 和 [毫米制 DXF](mechanical/V1.8-assembly-reference.dxf)。最终板为 60 × 99.5 mm、四角 R2、两个前安装孔，电池盒外接。

[嘉立创可编辑工程](hardware/遥控器V1.8_60x99.5mm_四角R2.epro2) · [同版投板 Gerber](hardware/遥控器V1.8_60x99.5mm_四角R2_投板Gerber.zip) · [显示屏两张原厂图](hardware/display)

## 获取源码

~~~sh
git clone --recurse-submodules https://github.com/Voltz1037/Air_Conditioner_Control.git
~~~

已克隆仓库时，运行 `git submodule update --init --recursive` 获取指定版本的协议库和 CMSIS。进入 `firmware-f051` 后使用 Python 3 和 Arm Compiler 6.11 运行 `python build.py`。

## 固件校验

镜像大小为 65,000 字节，加载地址为 `0x08000000`。SHA-256 为 `1cd9838a6bec9eb2295afc7df790677211693bcee627e2634d53f47c0688d98d`。
