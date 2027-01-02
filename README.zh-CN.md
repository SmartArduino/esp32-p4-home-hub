中文 | [English](README.md)

# P4 Home Hub

**一块 ESP32-P4 开发板就是一台智能家居中枢。不需要树莓派,不需要 Python,不需要 Linux。** 插上电,在触摸屏上选好 Wi-Fi,你的 MQTT 设备就会自己出现。

<p align="center"><img src="docs/web-ui.png" width="640" alt="中枢的网页管理界面:设备卡片和两条自动化"></p>
<p align="center"><sub>中枢自带的网页界面,用样例数据在浏览器中运行的截图。</sub></p>

Home Assistant 很好,但它需要一台常开的电脑、一整套 Python 环境和定期维护。对只有十几个插座、灯和传感器的家庭来说太重了。P4 Home Hub 只保留最核心的部分:

| 核心功能 | 中枢的做法 |
| --- | --- |
| **连接设备** | 内置 MQTT 服务器(Mosquitto),设备直接连到中枢。 |
| **发现设备** | 识别 Home Assistant 的 MQTT 自动发现格式,能向 Home Assistant 自报家门的设备,在这里同样免配置出现。 |
| **显示与控制** | 5 寸触摸屏和网页上的卡片,点一下开关。 |
| **自动化** | "当*某设备*打开 / 关闭 / 高于 / 低于某值时,把*另一个设备*打开 / 关闭",在网页上编辑,重启后保留。 |
| **管理** | 全部通过这两个界面完成。Wi-Fi 在触摸屏上设置,没有配置文件,也不需要 `menuconfig`。 |

几秒启动,功耗和一个手机充电器差不多,整套固件就是一个烧录镜像。

> **状态:** 已用 ESP-IDF v5.5.3 编译通过。设备注册和自动化规则有在电脑上运行的测试覆盖,网页界面在浏览器里对着模拟接口操作验证过。第一版的上板测试还没有做完,可能有问题,欢迎[反馈](../../issues)。

**开发板资料站:** [接线和开发环境教程](https://p4a.doit.am/docs/) · [引脚和原理图](https://p4a.doit.am/hardware/) · [项目介绍](https://p4a.doit.am/apps/hub/)

## 能接什么设备

所有会发布 **Home Assistant MQTT 自动发现**消息的设备或网桥,例如 Zigbee2MQTT、MQTT 模式的 ESPHome、打开了 Home Assistant 发现的 Tasmota、OpenMQTTGateway。

支持的实体类型:**switch**、**light**(开 / 关)、**sensor**、**binary_sensor**。最多 48 个实体、16 条规则。

不支持:亮度和颜色、空调、窗帘、摄像头、脚本、场景、历史记录、多用户、加载项,以及 MQTT 之外的集成。模板只支持取字段的写法(`{{ value_json.temperature }}`)。需要这些功能,请使用 Home Assistant。

## 硬件

只要一块板子,不用接线:

- **ESPP4-A 开发板**(ESP32-P4 DevKit v1.1)和配套的 4.96 寸 MIPI-DSI 触摸屏。
- 一根 USB-C 线或 5 V 电源。

购买:[淘宝](https://item.taobao.com/item.htm?id=1095988190697)(国内)· [Doiting 商城](https://www.doiting.com/product/esp32-p4-development-board-with-espp4-a-module-dual-core-risc-v-dual-band-wi-fi-6-bluetooth-5-4-mipi/)(海外)。

模组内置 2.4 GHz 和 5 GHz Wi-Fi,中枢可以接在 5 GHz 网络上,设备留在 2.4 GHz,只要路由器把两个频段桥接在一起(家用路由器都是这样)。

## 安装

需要 ESP-IDF v5.5 及以上(本仓库用 v5.5.3 编译)。

```sh
git clone --recursive https://github.com/SmartArduino/esp32-p4-home-hub
cd esp32-p4-home-hub
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

芯片版本为 v3.x 的 ESP32-P4 烧录需要 esptool 4.12.0 及以上(在 ESP-IDF 环境里执行 `pip install -U esptool`)。

## 第一次使用

1. 在触摸屏上打开 **Settings → Wi-Fi setup**,点选你的网络并输入密码。中枢会记住它。
2. **Settings** 页会显示中枢的地址。请在路由器里给中枢固定这个地址,因为设备要指向它。
3. 在每个设备(或 Zigbee2MQTT)里,把 MQTT 服务器设为这个地址,端口 `1883`,不填用户名,并打开 Home Assistant 自动发现。
4. 设备会出现在屏幕上。用浏览器打开 `http://<中枢地址>` 添加自动化。

## 需要知道的

- MQTT 服务器和网页**都没有密码**。请只在可信的家庭网络里使用,不要把端口映射到公网。
- 发现的设备保存在内存里。重启后中枢会广播上线消息(`homeassistant/status: online`),遵循约定的设备几秒内会重新报到。
- 规则只在条件刚成立的那一刻动作一次。"高于 26"在温度越过 26 时触发,之后的每次上报不会重复触发。
- 触摸屏可以显示常用汉字的设备名。界面文字目前是英文。

## 同一块板子还能跑 PXA:应用和游戏

<p align="center"><img src="https://raw.githubusercontent.com/SmartArduino/pxa-workspace/master/docs/images/pxa-store-install-espp4-a.gif" width="220" alt="ESPP4-A 运行 PXA:打开商城并安装应用"></p>

P4 Home Hub 是单一用途的固件。同一块 ESPP4-A 开发板还能运行 [PXA](https://pxa.doit.am),一个带桌面和应用商城的开源应用系统,应用和游戏通过 Wi-Fi 安装,不用重新烧录。板子同一时间运行其中一个,通过烧录切换。

- 网页烧录 PXA:[pxa.doit.am/flash](https://pxa.doit.am/flash)
- 源码:[pxa-system](https://github.com/SmartArduino/pxa-system) · [pxa-apps](https://github.com/SmartArduino/pxa-apps) · [pxa-workspace](https://github.com/SmartArduino/pxa-workspace)

## 代码结构

| 文件 | 作用 |
| --- | --- |
| [`main/core.c`](main/core.c) | 从发现消息建立设备表、跟踪状态、执行规则。纯 C,不调用 ESP-IDF。 |
| [`main/hub.c`](main/hub.c) | 运行 MQTT 服务器,让中枢作为客户端连上去,把规则存进 NVS。 |
| [`main/ui.c`](main/ui.c) | LVGL 9 触摸界面,包括带屏幕键盘的 Wi-Fi 设置。 |
| [`main/web.c`](main/web.c)、[`main/web/index.html`](main/web/index.html) | 管理网页和 5 个接口的 JSON API。 |
| [`main/net.c`](main/net.c) | 使用标准 `esp_wifi` 接口的 Wi-Fi。 |

核心部分不依赖硬件,测试可以在任何有 gcc 的电脑上运行:

```sh
IDF_PATH=~/esp/esp-idf sh test/run.sh
```

规则是一个 JSON 数组,`POST /api/rules` 接受的也是这个格式:

```json
[{"when": "bedroom_temperature", "is": "above", "value": 26, "then": "fan_relay", "turn": "on"}]
```

板级定义和无线组件来自 [ESPP4-A 仓库](https://github.com/SmartArduino/ESPP4-A),以子模块形式放在 `third_party/` 下。

## 计划

- 按时间触发的规则(日出、定时),以及多条件规则。
- 灯的亮度,窗帘和空调卡片。
- MQTT 服务器和网页的密码。
- 重启后保留已发现的设备。
- 利用模组的 BLE 直接读取蓝牙传感器,不需要网桥。
- 中文界面。

欢迎提 PR。

## 相关项目

- [esp32-p4-ha-panel](https://github.com/SmartArduino/esp32-p4-ha-panel):继续用 Home Assistant 的话,同一块板子做它的触摸中控和摄像头。
- [esp32-p4-airscope](https://github.com/SmartArduino/esp32-p4-airscope):双频 Wi-Fi 和 BLE 扫描仪。
- [esp32-p4-mijia-panel](https://github.com/SmartArduino/esp32-p4-mijia-panel):同一块板子上的米家中控屏(非官方),米家 App 扫码登录。
- [esp32-p4-music-player](https://github.com/SmartArduino/esp32-p4-music-player):同一块板子上的触摸屏音乐播放器,播放 TF 卡里的 MP3 和 WAV,带封面和滚动歌词。
- [xiaozhi-esp32-p4-a](https://github.com/SmartArduino/xiaozhi-esp32-p4-a):同一块板子上的小智 AI 语音助手移植。
- [esp32-p4-wifi-csi](https://github.com/SmartArduino/esp32-p4-wifi-csi):用 5 GHz Wi-Fi CSI 做无摄像头的人体活动识别,ESP32-P4 本地推理(基于乐鑫 Function EV Board)。
- [esp32-p4-live-voice](https://github.com/SmartArduino/esp32-p4-live-voice):用 OpenAI Live API 实时语音和画面对话,Wi-Fi 和 API Key 在网页上用蓝牙配置(非官方,还没有上板测试)。
- [esp32-p4-cast](https://github.com/SmartArduino/esp32-p4-cast):无线投屏接收器,支持安卓手机镜像、浏览器共享电脑屏幕、照片,以及隔空播放和 DLNA 音乐(已编译通过,还没有上板测试)。
- [esp32-p4-matter-panel](https://github.com/SmartArduino/esp32-p4-matter-panel):Matter 中控屏,用板上的摄像头扫码添加设备,在局域网内控制灯、窗帘、空调、门锁和传感器(已编译通过,还没有上板测试)。
- [tessera-deck](https://github.com/SmartArduino/tessera-deck/tree/espp4-a):电脑的触摸快捷键面板,用 USB 连接(移植自 MIT 开源项目,已编译通过,还没有上板测试)。
- [tiny386](https://github.com/SmartArduino/tiny386/tree/espp4-a/esp/espp4a):带屏幕键盘的 DOS 电脑,开机就是 FreeDOS,不用插卡(已编译通过,还没有上板测试)。
- [esp32flight](https://github.com/SmartArduino/esp32flight/tree/espp4-a):桌面航班雷达,显示附近飞机的航线、高度和机型(已编译通过,还没有上板测试)。
- [draftling](https://github.com/SmartArduino/draftling/tree/espp4-a):专心写作机,接键盘写 Markdown,支持拼音输入(已编译通过,还没有上板测试)。
- [esp32-usb-to-airprint](https://github.com/SmartArduino/esp32-usb-to-airprint/tree/espp4-a):让 USB 打印机支持 AirPrint 无线打印(已编译通过,还没有上板测试)。
- [esp32-p4-airscope-pro](https://github.com/SmartArduino/esp32-p4-airscope-pro):Wi-Fi 信道占用分析和抓包,存成 Wireshark 文件(已编译通过,还没有上板测试)。
- [awesome-esp32-p4](https://github.com/SmartArduino/awesome-esp32-p4):130 多个 ESP32-P4 开源项目。

## 许可

Apache-2.0,见 [LICENSE](LICENSE)。MQTT 服务器是 Eclipse Mosquitto(EPL-2.0 / EDL-1.0),通过 `espressif/mosquitto` 组件引入。ESPP4-A 子模块里的无线组件是预编译库,使用它自己的许可,见该仓库的 NOTICE。

Home Assistant 是其所有者的商标。本项目是独立项目,只读取公开的 MQTT 发现格式,与 Home Assistant 项目没有隶属或背书关系。
