# CapHost S76 Pocket — 硬件架构冻结规格书（EVT-1 / CapEDA Flagship #2）

> **产品定位**：面向 AI 智能体与客厅/移动视频会议的 **无风扇 0 dBA 口袋级 ARM64 AI 迷你主机**（与 1 号作品圆柱形 `Voice Puck S31` 组成「天圆地方 · 双子星」硬件套装）。  
> **操作系统与软件栈**：Debian 12/13 ARM64（最小化 DRM/KMS 无重型桌面）+ `CapSurf` 原生 CP 浏览器 + CP 硬件加速视频会议客户端（Rockchip MPP VPU）+ 无头 `Claude Code` + 无头 `AGY` + 住宅 IP 云端 Capdux 加密隧道代理（状态存云端 Capdux）。  
> **开源协议**：硬件 `CERN-OHL-W-2.0` ｜ 固件与配置脚本 `MIT`

---

## 一、核心工业设计与物理尺寸（与 Voice Puck S31 黄金配套）

| 指标 | `CapHost S76 Pocket`（主机） | `Voice Puck S31`（语音盒子） | 双子星设计协同 |
| :--- | :---: | :---: | :--- |
| **外廓尺寸** | **`84.0 × 84.0 × 28.0 mm`**（外圆角 `R12.0 mm`） | `Ø76.0 × 39.0 mm` | 语音盒子可居中叠放在主机顶盖上，四周留出 **4.0 mm 等宽极简边框**；叠放总高仅 `67 mm` |
| **主体材质与工艺** | 6063-T5 铝合金（EVT 样机 CNC 一体铝底中框 / 量产 `84×84 R12` 挤压方铝管）+ `0.6mm×45°` 钻石倒角 + 180 目喷砂阳极氧化 | 6063-T5 Ø76 阳极氧化圆铝管 + `0.75mm×45°` 钻石倒角 | 同色系阳极氧化 + 同材质磨砂黑 PA12 透波顶盖 + 同色青色呼吸微光 |
| **射频零屏蔽方案** | 顶部 `+8.5 mm` **MJF PA12 非导电磨砂黑顶盖**，内置 **2×2 MIMO 双正交 2.4G/5G FPC 天线**（间距 ≥ 55 mm，90° 正交极化） | 顶部 `+7.0 mm` MJF PA12 顶盖，内置 2.4G FPC 天线 | 彻底绕开铝合金法拉第笼，实测双频 Wi-Fi 6 无衰减 |
| **散热与声学噪音** | **100% 纯被动无风扇（0 dBA）**：倒装 RK3576 核心板经 `3.0 W/m·K` 导热硅胶垫直贴 2.5mm CNC 铝底并扩散至四壁铝框，持续散热 `6.0–6.5 W`，短时脉冲 `10 W` 由 150g 铝壳热容吸收 | 无风扇 0 dBA | 客厅视频会议与桌面录音零主机风扇底噪 |
| **整机重量** | **~210 g** | ~185 g | 整套双子星 < 400 g，随身收纳包即走 |

---

## 二、核心板（SOM）+ CapEDA 自研载板架构与三档 SKU

采用 **「成熟量产 RK3576 核心板（SOM，50×50mm，含 RK3576 + LPDDR5 + UFS/eMMC + RK806 PMIC）+ CapEDA 自研 `76 × 76 mm` 4 层载板」**，一块统一载板通吃全部 3 个档位（零重复开板费、首版点亮率 >95%）：

| SKU 档位 | 核心板内存 | `zstd` ZRAM 策略 | 等效可用内存 | 系统盘 + 扩展存储 | 适用场景 | 预估 BOM |
| :--- | :---: | :---: | :---: | :--- | :--- | :---: |
| **入门版（Entry）** | `8 GB LPDDR4X/5` | `6 GB zstd` | **~12.5 GB** | `64 GB eMMC 5.1`（预留 M.2 2242 空槽） | 客厅会议 + CapSurf + 单路语音智能体 | ¥520–620 |
| **标准版（Standard · 主力）** | `16 GB LPDDR5` | `10 GB zstd` | **~24 GB** | `128 GB UFS 2.0`（~1,200 MB/s，预留 M.2 空槽） | 全套 Cap 应用 + 4K 会议 + **Claude Code & AGY 双开** | ¥780–920 |
| **豪华版（Deluxe · 旗舰）** | `16 GB LPDDR5`（RK3576 满配） | `12 GB zstd` + **NVMe writeback** | **~28 GB+** | `128 GB UFS 2.0` + **预装 1 TB M.2 2242 NVMe SSD** | 多智能体并发 + 本地编译 + 家庭离线知识库 | ¥1,250–1,450 |

### Debian 出厂 `zstd` ZRAM 黄金配置（`/etc/sysctl.d/99-caphost-zram.conf`）
- `comp_algorithm = zstd`（A72 上 level 1 吞吐 >600 MB/s，JSON/Markdown/代码/JS 堆压缩比 `3.2:1 ~ 4.0:1`）
- `vm.swappiness = 130` ｜ `vm.page-cluster = 0` ｜ `vm.watermark_boost_factor = 0` ｜ `vm.watermark_scale_factor = 125`
- 豪华版开启 `CONFIG_ZRAM_WRITEBACK=y` 将极冷内存页自动沉淀至 NVMe，彻底杜绝 OOM。

---

## 三、RK3576 高速 SerDes 零冲突分配与全 Type-C 背面接口

背面全部接口统一 `3.2 mm` 低矮齐平高度、一字排开（总宽 ~62 mm，相邻 USB-C 中心距 ≥ `14.0 mm`），机身正面零开孔：

| 背面接口 / 板载模块 | RK3576 原生总线 | 关键器件与保护设计 | 功能定位 |
| :--- | :--- | :--- | :--- |
| **`J_PD`：USB-C 供电专口** | 独立供电输入（非数据） | **`CH224K`（ESSOP-10）** PD 12V/3A 诱骗（`1kΩ+1µF` VDD 限流、`24kΩ` `CFG1=12V`、无外部冲突 5.1k）+ **`TPS565201` 同步 12V→5.07V/5A Buck**（`BOOT 100nF` + `56k/10k` FB，峰值负载率 59% PASS）+ `TLV62569` 3.3V/2A Buck | 通用 36W GaN 供电，5A 高余量同步效率低发热，全负载不触发过流保护 |
| **`J_HUB`：USB-C 3.0 扩展坞口** | 独立 `USB3_OTG0 / DP 1.4` | **真 24-Pin USB 3.2 Gen1 Type-C**（`A2/A3 TX1` 串 `100nF` AC 耦合电容 + `B11/B10 RX1` + `DP/DM` + `22kΩ Rp`）+ `USBLC6` ESD + `TPS2553` `2.0A` 限流 | 接 USB 3.0 拓展坞（移动硬盘/键鼠/可选千兆网口）；出差支持 DP Alt Mode；兼做 MaskROM 刷机口 |
| **`J_CAM`：USB-C 3.0 摄像头口** | `Combo PHY 1 (USB 3.0)` | **真 24-Pin USB 3.2 Gen1 Type-C**（`A2/A3 TX1` 串 `100nF` AC 耦合电容 + `B11/B10 RX1` + `DP/DM` + `22kΩ Rp`）+ `USBLC6` ESD + `TPS2553` `1.5A` 限流 | **独立 USB 控制器硬件隔离**，外接移动硬盘满速读写时视频会议摄像头绝不掉帧 |
| **`J_HDMI`：Mini-HDMI 2.1** | 独立 `HDMI 2.1 TX PHY` | **完整 4 对 TMDS 差分（`TX0/TX1/TX2/TXC`）+ `DDC_SCL/SDA` + `CEC` + `HPD`** + `1N5819W` 5V 防倒灌肖特基 + ESD | 4K@60/120Hz 直连客厅/酒店电视，彻底杜绝电视 5V 反灌 |
| **板载 `M.2 2242 NVMe`（背面）** | `Combo PHY 0 (PCIe 2.1 x1)` | `M.2 Key-M` 连接器 + **`2× 100nF` 0402 `PCIE_TX` AC 耦合电容** + 独立 `3.3V/2A` Buck | 预装/升级 1 TB NVMe SSD（~450 MB/s） |
| **板载 `Wi-Fi 6 + BT 5.4` 模组** | `SDIO 3.0` + `UART` + `PCM` | `RTL8852BS` / `AP6275S`（双 `IPEX-4` 接顶盖正交 2×2 MIMO 天线） | 家庭 `STA+STA` / 出差 `STA+AP` 并发；BLE 5.4 实现 Voice Puck 开箱自动配网 + 无线键鼠 + 蓝牙耳机 |
| **系统守卫与交互** | `I2C` + `PWM` + `SPI/GPIO` | **`HYM8563` RTC + `32.768 kHz` 晶振 + `BAT54C` 主电/CR1220 自动无缝切换双二极管** + 顶部 `WS2812B` 青色呼吸光带 + 隐藏 `SW_PWR` / `SW_MASKROM` | 家庭断电来电自动重连 Capdux，插电零耗电池、断电时间永不漂移 |
