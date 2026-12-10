# stm32-lab

STM32F103C8T6 的学习与项目记录。所有代码在本机用 Keil + ST-Link 编译下载，硬件是常见的"蓝板"最小系统。

## 硬件

| 部件 | 型号 / 说明 |
|---|---|
| 主控 | STM32F103C8T6 最小系统板（64KB Flash） |
| 下载器 | ST-Link V2（SWD） |
| 显示 | 0.96" OLED，SSD1306 驱动，I2C 接口 |
| 传感器 | 光敏模块 + 热敏电阻模块（均为模拟量输出 AO） |
| 其他 | 面包板、杜邦线、LED、按键、蜂鸣器 |

## 接线

| 外设 | 引脚 | 说明 |
|---|---|---|
| OLED SCL | PB8 | I2C1 重映射 |
| OLED SDA | PB9 | I2C1 重映射 |
| OLED VCC | 3.3V | 不要接 5V |
| 光敏 AO | PA0 | ADC1_IN0，优先通道 1 |
| 热敏 AO | PA1 | ADC1_IN1，优先通道 2 |
| 板载 LED | PC13 | 低电平点亮 |

## 目录

| 目录 | 内容 | 状态 |
|---|---|---|
| `01-collector` | 多参数采集器：光照采集 + OLED 显示 + 串口上报 + 阈值报警 | 进行中 |

## 开发日志

| 日期 | 版本 | 做了什么 | 卡在哪 / 学到什么 |
|---|---|---|---|
| 12-07 | V0 | CubeMX 建工程，配 HSE 8MHz + PLL×9 = 72MHz，PC13 闪烁 | 时钟树只要在 HCLK 填 72，PLL 倍数会自动算；SYS 的 Debug 必须选 Serial Wire，否则下载一次后 SWD 引脚被复用，连不上板子 |
| 12-08 | V1 | OLED 驱动跑通，显示 `Hello` 和数字 | 一开始把标准库版本的 OLED.c 直接拷进 HAL 工程，报 18 个错误——`GPIO_InitTypeDef`、`RCC_APB2PeriphClockCmd` 这些 HAL 里根本没有；改成 `HAL_I2C_Master_Transmit` 后正常 |
| 12-08 | V1.1 | 修屏闪 | `while(1)` 里每圈调 `OLED_Clear()`，整屏刷新几十赫兹，肉眼看就是闪；改成开机清一次、循环里只局部刷新 |
| 12-10 | V2 | 接入光敏电阻：PA0 → ADC1_IN0，单通道轮询读取，换算毫伏显示到 OLED | `HAL_ADC_Start` → `HAL_ADC_PollForConversion` → `HAL_ADC_GetValue` 三步缺一不可；12 位 ADC 的 0~4095 对应 0~3300mV，`v * 3300 / 4095` 全程整数运算 |
| 12-10 | V2.1 | 加入热敏电阻：PA1 → ADC1_IN1，改用 DMA 双通道，`adc_buf[0]` 光照、`adc_buf[1]` 温度 | 多通道不能轮询——F1 的 ADC 在扫描模式下只在整个序列结束时置一次 EOC；必须 Scan + DMA（Circular + MemInc + Half Word） |

## 踩过的坑

### 1. OLED 全黑，但 I2C 通信正常

初始化序列漏了电荷泵命令：

```c
OLED_WriteCommand(0x8D);
OLED_WriteCommand(0x14);   // 0x14 = 开电荷泵，0x10 = 关
```

OLED 面板需要约 7.5V 驱动电压，3.3V 不够，靠芯片内置电荷泵升压。不开泵，通信全对但屏不亮。

### 2. 显存没清，出现"全白带黑点"

`0xA5` 是强制全亮（不看显存），`0xA4` 才是显示显存内容。

上电后 GDDRAM 内容是随机的，所以切到 `0xA4` 会看到一片白底加零星黑点——那是随机显存的真实样子。初始化最后必须调用一次清屏。

### 3. 定时器中断风暴（4-4 定时器外部时钟实验）

只调了 `TIM_ETRConfig()` 配置 ETR 极性，**没有切到外部时钟模式**，TIM2 仍然按内部 72MHz 计数。

`Period = 10`、`Prescaler = 1` 时，更新中断频率达到 7.2MHz，CPU 全部耗在中断里，主循环饿死，OLED 一片黑。

正确写法：

```c
TIM_ETRClockMode2Config(TIM2, TIM_ETRGPSC_OFF, TIM_ExtTRGPolarity_NonInverted, 0x0F);
```

### 4. 软件模拟 I2C 时序过快

72MHz 下 GPIO 翻转极快，不加延时实际速率会超过 SSD1306 的 400kHz 上限，屏不响应。

### 5. ADC 读数永远不变（DMA 已配好）

现象：`HAL_ADC_Start_DMA` 返回 `HAL_OK`，DMA 是 Circular，但 `adc_buf` 的数字一直不动。

原因：`hadc1.Init.ContinuousConvMode = DISABLE`。

ADC 转换完一轮（两个通道）就停了，而 DMA 只是循环搬运**已有**的数据。**DMA 不产生数据，只搬数据。**

改法：CubeMX → ADC1 → Parameter Settings → Continuous Conversion Mode = **Enabled**。改完重新生成，确认 `main.c` 里那一行变成 `ENABLE`。

### 6. 多通道 ADC 不能轮询

F1 的 ADC 在扫描模式下，**只有整个序列结束时才置一次 EOC**。用 `PollForConversion` 读第一次拿到通道 0，第二次拿到的还是同一个值。

所以多通道必须配 **Scan + DMA**：

| 参数 | 值 |
|---|---|
| Scan Conversion Mode | Enabled |
| Number Of Conversion | 通道数 |
| DMA Mode | Circular |
| DMA Memory Increment | 勾上（否则所有通道挤在 `adc_buf[0]`） |
| DMA Data Width | Half Word（对应 `uint16_t`） |

### 7. `(uint32_t *)adc_buf` 的强转

`HAL_ADC_Start_DMA` 的第二个参数类型是 `uint32_t *`，但数组必须是 `uint16_t`——**类型跟着 DMA 的 Data Width 走，不是跟着函数签名走**。

如果真把数组声明成 `uint32_t adc_buf[2]`，DMA 仍按 2 字节写入，会把 `adc_buf[0]` 写成两个通道拼起来的怪数，`adc_buf[1]` 永远是 0。**不会报错，只会出错。**

## 学到的东西

- **看现象定位，不要猜**：屏黑先量电压，再判断是"没通电"还是"通了但没显示"
- **一次只改一个变量**：调不通的时候，把 Timer 注释掉只留 OLED，能一刀切开是软件还是硬件
- **库只是壳**：标准库和 HAL 改的是 API，寄存器操作的本质没变，所以能互相迁移
- **物理世界不干净**：光敏在阈值附近会抖，一次亮暗变化可能产生十几个边沿，硬件滤波不够就得软件补

## 编译与下载

1. CubeMX 打开 `01-collector/01-collector.ioc`，改完外设后 **GENERATE CODE**
2. Keil 打开 `01-collector/MDK-ARM/01-collector.uvprojx`
3. F7 编译，F8 下载

> 自己写的代码必须放在 `/* USER CODE BEGIN */` 与 `/* USER CODE END */` 之间，否则重新生成会被 CubeMX 覆盖。
