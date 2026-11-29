# 多品牌学习型空调遥控器

硬件 V1.8 使用 STM32F051C8T6、128×64 液晶屏和两节 AAA 电池。AC-F051/1 固件提供 12 种内置红外协议、4 个设备档案及 64 个学习场景。

[用户手册](./遥控器用户手册.md) · [可直接烧录的固件](./firmware-f051/build/remote.bin) · [固件构建和烧录说明](./firmware-f051/使用说明.md)

## 获取源码

~~~sh
git clone --recurse-submodules https://github.com/Voltz1037/Air_Conditioner_Control.git
~~~

已克隆仓库时，运行 `git submodule update --init --recursive` 获取指定版本的协议库和 CMSIS。进入 `firmware-f051` 后使用 Python 3 和 Arm Compiler 6.11 运行 `python build.py`。

## 固件校验

镜像大小为 52,260 字节，加载地址为 `0x08000000`。SHA-256 为 `aa6d2ae4f2d61a62134f3d0fc5cda09c76f4057381b35808b6887154d35fb570`。
