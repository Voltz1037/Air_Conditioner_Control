# 多品牌学习型空调遥控器

硬件 V1.8 使用 STM32F051C8T6、128×64 液晶屏和两节 AAA 电池。AC-F051/1.2 固件提供 21 个可试发的协议及机型配置、4 个设备档案及 64 个学习场景。

[用户手册](./遥控器用户手册.md) · [可直接烧录的固件](./firmware-f051/build/remote.bin) · [固件构建和烧录说明](./firmware-f051/使用说明.md)

## 接手项目

软件和硬件从 [全系统交接](docs/全系统交接.md) 开始。制作 3D 打印外壳时，使用 [V1.8 定位尺寸与装配说明](docs/外壳建模与装配.md) 和 [毫米制 DXF](mechanical/V1.8-assembly-reference.dxf)。最终板为 60 × 99.5 mm、四角 R2、两个前安装孔，电池盒外接。

[嘉立创可编辑工程](hardware/遥控器V1.8_60x99.5mm_四角R2.epro2) · [同版投板 Gerber](hardware/遥控器V1.8_60x99.5mm_四角R2_投板Gerber.zip) · [显示屏两张原厂图](hardware/display)

## 获取源码

~~~sh
git clone --recurse-submodules https://github.com/Voltz1037/Air_Conditioner_Control.git
~~~

已克隆仓库时，运行 `git submodule update --init --recursive` 获取指定版本的协议库和 CMSIS。进入 `firmware-f051` 后使用 Python 3 和 Arm Compiler 6.11 运行 `python build.py`。

## 固件校验

镜像大小为 61,608 字节，加载地址为 `0x08000000`。SHA-256 为 `d1569a711865b3a6f01e0a880e7f0c20a46b5a3ac0faff655ba5c171dcfe8627`。
