# Remote Hồng Ngoại Đa Năng và Giám Sát Môi Trường Hỗ Trợ FOTA

[![Nền tảng: ESP32-C3](https://img.shields.io/badge/Ph%E1%BA%A7n%20c%E1%BB%A9ng-ESP32--C3%20Super%20Mini-red.svg)](https://www.espressif.com/)
[![Môi trường: PlatformIO](https://img.shields.io/badge/Framework-PlatformIO%20%2F%20Arduino-orange.svg)](https://platformio.org/)
[![Giao thức: MQTT TLS](https://img.shields.io/badge/Giao%20th%E1%BB%A9c-MQTT%20TLS%208883-blue.svg)](https://www.emqx.com/)
[![Dashboard: Node-RED](https://img.shields.io/badge/UI-Node--RED%20Dashboard-red.svg)](https://nodered.org/)

---

## 1. Thông Tin Đề Tài

* **Tên đề tài:** Remote Hồng Ngoại Đa Năng và Giám Sát Môi Trường Hỗ Trợ FOTA
* **Môn học:** Phát triển ứng dụng IOT
* **Sinh viên thực hiện:** Nguyễn Hoàng Đức ([@Nhdnguyenhoangduc](https://github.com/Nhdnguyenhoangduc))
* **Giảng viên môn học:** Nguyễn Anh Tuấn
* **Kho lưu trữ công khai (Public Repo):** [https://github.com/Nhdnguyenhoangduc/IOT_Smart_Remote](https://github.com/Nhdnguyenhoangduc/IOT_Smart_Remote)
* **Video Demo Sản Phẩm (YouTube):** <!-- Thay URL bên dưới bằng link YouTube sau khi đăng --> [Xem Video Demo trên YouTube (Đang cập nhật link)](https://www.youtube.com/)

---

## 2. Tổng Quan Dự Án

**Remote Hồng Ngoại Đa Năng và Giám Sát Môi Trường Hỗ Trợ FOTA** là thiết bị IoT biên (Edge Device) phát triển trên vi điều khiển **ESP32-C3 Super Mini Zero**, giải quyết bài toán kết nối và điều khiển tập trung cho các thiết bị điện gia dụng sử dụng sóng hồng ngoại truyền thống (tivi, điều hòa không khí, quạt điện, thiết bị âm thanh...) mà không cần thay mới phần cứng gia dụng.

Hệ thống vận hành linh hoạt theo **3 chế độ đồng thời**:
1. **Remote cầm tay độc lập (Offline Standalone):** Trang bị 6 nút bấm vật lý xử lý qua ngắt phần cứng (ISR) và `OneButton`. Thiết bị hỗ trợ học lệnh trực tiếp từ remote gốc, nạp nhanh từ kho mã Universal tích hợp sẵn và lưu trữ bền vững trong LittleFS (`profiles.json`) cùng NVS (`Preferences`), hoạt động bình thường ngay cả khi không có Wi-Fi hay Internet.
2. **Web UI Cục bộ & AP Fallback (Local Web Server):** Tích hợp `ESPAsyncWebServer` phục vụ giao diện Web App nén Gzip lưu trong PROGMEM (`index.html`). Khi mất Wi-Fi/MQTT quá 15 giây hoặc khi người dùng nhấn giữ nút `FUNC (N5)` trong 3 giây, thiết bị tự động phát Access Point (`Universal-Smart-Remote`) để cấu hình Wi-Fi, học lệnh, dò mã thiết bị (IR Scan / AC Auto-Detect) và điều khiển trực tiếp qua trình duyệt.
3. **Cổng kết nối IoT Đám mây (Cloud Telemetry & Fleet Control):** Đồng bộ hai chiều qua giao thức MQTT mã hóa TLS (Port 8883) tới EMQX Cloud Broker. Người dùng theo dõi nhiệt độ/độ ẩm từ cảm biến DHT11, quản lý nhiều thiết bị (Fleet Management) và điều khiển từ xa trên **Node-RED Dashboard**.

Điểm nhấn cốt lõi của đề tài là cơ chế **Cập nhật Firmware qua mạng (FOTA) chống biến thành cục gạch (Anti-Brick Rollback)** qua HTTPS kết hợp xác thực mã băm **SHA-256** và bộ đếm giám sát an toàn **180 giây**, giúp thiết bị tự động hoàn nguyên về firmware ổn định trước đó nếu xảy ra sự cố:
* Mất kết nối mạng, Wi-Fi chập chờn hoặc mất nguồn đột ngột trong khi tải/nạp firmware.
* Tệp firmware `.bin` bị lỗi hoặc sai lệch mã kiểm tra toàn vẹn SHA-256.
* Firmware mới bị treo vòng lặp, crash (Watchdog Reset) hoặc không thể kết nối lại Wi-Fi/MQTT trong vòng 180 giây sau khởi động.

---

## 3. Đặt Bài Toán & Nhu Cầu Thực Tế

### 3.1. Các vấn đề tồn tại trong thực tế
1. **Phân mảnh thiết bị điều khiển trong gia đình:** Mỗi phòng thường có 4–6 chiếc remote riêng biệt (TV, điều hòa, quạt, đầu thu, loa...). Việc thất lạc remote hoặc hết pin gây bất tiện trong sinh hoạt hằng ngày.
2. **Lãng phí khi thay thế thiết bị cũ:** Phần lớn điều hòa và quạt điện đời cũ vẫn hoạt động bền bỉ nhưng thiếu kết nối IoT để điều khiển từ xa hoặc tự động hóa theo nhiệt độ phòng.
3. **Rủi ro lỗi "biến thành cục gạch" khi cập nhật OTA từ xa:** Các thiết bị IoT giá rẻ nếu gặp sự cố mất điện, rớt mạng hoặc lỗi firmware khi nạp OTA thông thường sẽ bị treo vĩnh viễn, buộc phải tháo vỏ và nạp lại qua cáp USB.

### 3.2. Mục tiêu giải pháp
Xây dựng một thiết bị nhỏ gọn, chi phí linh kiện thấp, hoạt động tin cậy ở cả chế độ ngoại tuyến (Offline), cục bộ (Local AP/Web UI) và đám mây (MQTT TLS + Node-RED), tích hợp kho mã Universal phong phú và cơ chế tự phục hồi firmware (Zero-Brick FOTA Rollback).

---

## 4. Kiến Trúc Hệ Thống & Sơ Đồ Khối (System Architecture)

```mermaid
flowchart TD
    subgraph CLOUD_TIER ["Tầng Đám Mây & Bảng Điều Khiển"]
        UserClients["Máy tính cá nhân / Smartphone"] <-->|"WebSockets / HTTP (/ui)"| NodeRED["Node-RED Dashboard Engine"]
        NodeRED <-->|"MQTT over TLS (Port 8883)"| EMQX["EMQX Serverless Cloud Broker"]
        GitHubReleases["GitHub Releases (CDN)"] -.->|"HTTPS Tải firmware.bin"| FOTAEngine
    end

    subgraph HARDWARE_TIER ["Thiết Bị Phần Cứng (ESP32-C3 Super Mini Zero)"]
        NetTask["Task Mạng, MQTT TLS, DHT11 & FOTA"] <--> FOTAEngine["Anti-Brick FOTA Engine (SHA-256 + 180s Rollback)"]
        NetTask <-->|"FreeRTOS Queue"| IRTask["Task Điều Khiển IR & Nút Nhấn (Priority Cao)"]
        WebServer["ESPAsyncWebServer (Local Web UI / AP Fallback)"] <--> IRTask
        WebServer <--> NetTask

        NetTask -->|"Giao tiếp 1-Wire (GPIO 9)"| DHTSensor["Cảm biến DHT11 (Nhiệt độ & Độ ẩm)"]

        IRTask -->|"Phát xung PWM 38kHz (GPIO 1)"| IRTransmitter["4 LED Phát IR TSAL6100 (Đệm Transistor D882)"]
        IRReceiver["Mắt nhận IR VS1838B"] -->|"Đọc tín hiệu Data (GPIO 7)"| IRTask
        IRTask -->|"Đóng ngắt nguồn VCC (GPIO 8)"| IRReceiver
        IRTask <-->|"LittleFS (/profiles.json) & NVS"| FlashStorage["Lưu trữ tối đa 10 Profile x 5 Slot"]

        FOTAEngine -->|"Tín hiệu điều khiển (GPIO 10)"| RGBLED["LED RGB WS2812 Onboard"]

        Buttons["6 Nút nhấn vật lý (GPIO 5, 3, 4, 6, 2, 0)"] -->|"Ngắt ISR + OneButton"| IRTask
    end

    subgraph APPLIANCES ["Thiết Bị Điện Trong Phòng"]
        IRTransmitter -.->|"Tia hồng ngoại 940nm"| AC["Máy lạnh / Điều hòa nhiệt độ"]
        IRTransmitter -.->|"Tia hồng ngoại 940nm"| TV["Tivi / Màn hình trình chiếu"]
        IRTransmitter -.->|"Tia hồng ngoại 940nm"| Fan["Quạt điện"]
        RealRemote["Remote gốc của nhà sản xuất"] -.->|"Học mã / AC Auto-Detect"| IRReceiver
    end
```

---

## 5. Tính Năng Kỹ Thuật Nổi Bật

* **Kiến trúc đa tác vụ FreeRTOS & Bảo vệ Watchdog:** Tách biệt luồng xử lý nút nhấn/hồng ngoại (`irControlTask` ưu tiên cao, kết hợp ngắt phần cứng `ISR` và `OneButton`) với luồng mạng/MQTT/OTA/DHT11, đảm bảo phản hồi phím bấm tức thì và đóng băng ghi Flash khi đang nạp FOTA.
* **Điều khiển lai 3 chế độ:**
  * **6 nút cứng vật lý:** Điều khiển tức thì 5 nút lệnh trong Profile hiện tại (`N0`–`N4`), nhấn giữ `1.5s` để học lệnh trực tiếp tại chỗ, nhấn `N5 (FUNC)` để chuyển Profile hoặc giữ `3s` để kích hoạt AP Fallback.
  * **Local Web UI (`ESPAsyncWebServer`):** Giao diện web nhúng sẵn trong Flash (nén Gzip PROGMEM), hỗ trợ điều khiển, đổi tên nút/profile, học lệnh, chọn mã Universal, quét mã và cấu hình Wi-Fi mà không cần Internet.
  * **Cloud Dashboard (Node-RED + EMQX TLS 8883):** Điều khiển và giám sát từ xa mọi lúc mọi nơi, hỗ trợ quản lý nhiều thiết bị (Fleet).
* **Kho mã Universal tích hợp & Học lệnh thông minh:**
  * Hỗ trợ **11 dòng Tivi** phổ biến (Samsung, LG, Sony, Panasonic, TCL, Xiaomi, Sharp, Toshiba, Asanzo/Coocaa, Philips RC5/RC6), **9 dòng Quạt** (Mitsubishi, Panasonic, Senko, Vinawind, Asia/Sunhouse, Kangaroo, Electrolux, Midea, Hatari) và **35 biến thể Điều hòa Stateful** thuộc **19 nhóm hãng** (Daikin, Panasonic, LG, Samsung, Toshiba, Mitsubishi, Gree, Midea, Carrier, Sharp, Hitachi, Haier/Aqua, Fujitsu, TCL, Coolix, Mirage/Sumikura, Casper/Reetech, Funiki, Nagakawa).
  * Hỗ trợ bắt và phát lại chuỗi xung thô (**RAW pulse train lên tới 700 mẫu**) cho các thiết bị đặc thù.
  * Tích hợp tính năng **AC Auto-Detect** (tự động nhận diện giao thức điều hòa từ remote gốc trong 15s) và **IR Scan** (tự động dò mã thiết bị).
* **Quản trị tối đa 10 Profile động (`MAX_PROFILES = 10`):** Mỗi Profile quản lý 5 nút lệnh (`SLOTS = 5`), lưu trữ dưới dạng JSON trong LittleFS (`/profiles.json`) kết hợp NVS (`Preferences`).
* **Cấp nguồn thông minh cho mắt thu IR (Power Gating):** Mắt thu VS1838B chỉ được cấp nguồn qua `GPIO 8` khi kích hoạt chế độ học lệnh hoặc nhận diện điều hòa, giúp triệt tiêu nhiễu quang học nền và tiết kiệm năng lượng.
* **Cơ chế FOTA Chống Biến Thành Cục Gạch (Anti-Brick Rollback):**
  * Sử dụng bảng phân vùng 2 slot OTA (`app0`, `app1` trong `min_spiffs.csv`).
  * Tải firmware qua HTTPS và tính toán mã băm **SHA-256** theo luồng (`mbedtls/sha256.h`), chỉ chuyển boot khi khớp hoàn toàn.
  * Kích hoạt `verifyRollbackLater()` cùng bộ đếm **180 giây**: nếu firmware mới không kết nối được MQTT ổn định hoặc gặp lỗi crash, bootloader tự động hoàn nguyên về bản firmware cũ. Hỗ trợ cập nhật đơn lẻ hoặc **Fleet OTA** trên Node-RED.

---

## 6. Danh Mục Phần Cứng & Sơ Đồ Đấu Nối GPIO

### 6.1. Bảng linh kiện phần cứng thực tế

| Tên linh kiện | Thông số kỹ thuật | Số lượng | Vai trò trong hệ thống |
|:---|:---|:---:|:---|
| **Mạch ESP32-C3 Super Mini Zero** | Vi xử lý RISC-V 32-bit 160MHz, 4MB Flash, Wi-Fi 2.4GHz + BLE | 1 mạch | Khối điều khiển trung tâm và xử lý mạng |
| **LED phát hồng ngoại TSAL6100 5mm** | Bước sóng 940nm, công suất phát cao, góc chiếu rộng | 4 chiếc | Phát tín hiệu điều khiển thiết bị đa hướng, cự ly xa |
| **Transistor NPN D882 + Trở đệm** | Transistor công suất trung bình khuếch đại dòng | 1 bộ | Mạch đệm dòng lái cụm 4 LED phát IR TSAL6100 |
| **Mắt thu hồng ngoại VS1838B** | Tần số sóng mang 38kHz, tích hợp mạch lọc giải điều chế | 1 chiếc | Nhận và học tín hiệu từ remote gốc |
| **Cảm biến nhiệt độ & độ ẩm DHT11** | Dải nhiệt 0–50°C, dải ẩm 20–90% RH | 1 chiếc | Giám sát môi trường phòng theo thời gian thực |
| **Đèn LED RGB WS2812** | LED kỹ thuật số tích hợp sẵn trên bo mạch | 1 chiếc | Hiển thị trạng thái hoạt động và tiến độ FOTA |
| **Nút bấm cơ học (Tactile Switch)** | Nút nhấn nhả micro switch | 6 chiếc | Cụm nút bấm vật lý điều khiển, học lệnh và cấu hình AP |

### 6.2. Bảng phân bổ chân GPIO trên ESP32-C3 (`src/config.h`)

| Tên thiết bị / Chân nối | Chân GPIO | Chế độ cấu hình | Ý nghĩa chức năng |
|:---|:---:|:---:|:---|
| **LED Phát Hồng Ngoại (IR TX)** | `GPIO 1` | OUTPUT (PWM 38kHz) | Xuất sóng mang điều chế 38kHz qua transistor D882 lái 4 LED TSAL6100 (an toàn khi boot) |
| **Mắt Nhận Hồng Ngoại (IR RX)** | `GPIO 7` | INPUT | Đọc xung tín hiệu từ remote gốc |
| **Khóa Nguồn Mắt Nhận IR** | `GPIO 8` | OUTPUT | Bật nguồn (`HIGH`) khi học lệnh/nhận diện AC, tắt (`LOW`) để chống nhiễu |
| **Cảm biến Môi trường DHT11** | `GPIO 9` | INPUT_PULLUP (1-Wire) | Giao tiếp lấy dữ liệu nhiệt độ và độ ẩm định kỳ 10 giây |
| **LED RGB WS2812 Onboard** | `GPIO 10` | OUTPUT (Single-Wire) | Chỉ báo trạng thái hệ thống và tiến độ FOTA |
| **Nút Bấm N0 (ON/OFF - Slot 0)** | `GPIO 5` | INPUT_PULLUP + ISR | Nhấn nhanh: Phát Slot 0 \| Nhấn giữ 1.5s: Học lệnh Slot 0 |
| **Nút Bấm N1 (Slot 1)** | `GPIO 3` | INPUT_PULLUP + ISR | Nhấn nhanh: Phát Slot 1 \| Nhấn giữ 1.5s: Học lệnh Slot 1 |
| **Nút Bấm N2 (Slot 2)** | `GPIO 4` | INPUT_PULLUP + ISR | Nhấn nhanh: Phát Slot 2 \| Nhấn giữ 1.5s: Học lệnh Slot 2 |
| **Nút Bấm N3 (Slot 3)** | `GPIO 6` | INPUT_PULLUP + ISR | Nhấn nhanh: Phát Slot 3 \| Nhấn giữ 1.5s: Học lệnh Slot 3 |
| **Nút Bấm N4 (Slot 4)** | `GPIO 2` | INPUT_PULLUP + ISR | Nhấn nhanh: Phát Slot 4 \| Nhấn giữ 1.5s: Học lệnh Slot 4 |
| **Nút Bấm N5 (FUNC)** | `GPIO 0` | INPUT_PULLUP + ISR | Nhấn nhanh: Đổi Profile \| Nhấn giữ 3s: Ép bật Wi-Fi AP Fallback |

### 6.3. Hình ảnh Phần Cứng Thực Tế

#### Góc nhìn tổng thể mặt trên (Top-down View):
Bao gồm vi điều khiển ESP32-C3 Super Mini Zero, cảm biến nhiệt độ & độ ẩm DHT11, mắt thu hồng ngoại VS1838B, transistor D882 lái cụm 4 LED phát IR TSAL6100 5mm và cụm 6 nút bấm vật lý:

<p align="center">
  <img src="docs/images/hardware_top_view.jpg" alt="Tổng thể phần cứng thực tế" width="550">
</p>

#### Các góc nhìn chi tiết và kích thước thực tế trên tay:

| Cầm trên tay thực tế (Góc nghiêng) | Cạnh cụm 4 LED phát hồng ngoại TSAL6100 & nút nhấn |
|:---:|:---:|
| <img src="docs/images/hardware_handheld.jpg" width="360"> | <img src="docs/images/hardware_side_led.jpg" width="360"> |
| **Cạnh cổng USB-C & Mắt thu VS1838B** | **Cạnh cảm biến môi trường DHT11** |
| <img src="docs/images/hardware_side_usb.jpg" width="360"> | <img src="docs/images/hardware_side_dht.jpg" width="360"> |

---

## 7. Giao Diện Điều Khiển & Giám Sát

### 7.1. Node-RED Dashboard (Giám sát & Điều khiển Đám mây)
Bảng điều khiển trực quan trên nền tảng Web (`Smart IR`, tương thích máy tính, máy tính bảng và điện thoại thông minh), giao tiếp thời gian thực hai chiều với thiết bị qua MQTT TLS. Giao diện được tổ chức khoa học thành **5 Tab chức năng riêng biệt**:

#### 1) Tab Thiết bị — Quản lý đội thiết bị (Fleet Management)
Theo dõi tổng quan số lượng thiết bị (`Total`, `Online`, `Offline`), lọc/tìm kiếm nhanh, xem phiên bản firmware, cường độ Wi-Fi (`RSSI`), `IP` và đổi tên thiết bị:
<p align="center">
  <img src="docs/images/dashboard_devices.png" alt="Tab Thiết bị - Node-RED Dashboard" width="840">
</p>

#### 2) Tab Điều khiển — Tay cầm điều khiển từ xa
Chuyển đổi nhanh giữa các Profile thiết bị, điều khiển cụm phím hồng ngoại trực quan, xem log trạng thái và bật/tắt LED chỉ báo:
<p align="center">
  <img src="docs/images/dashboard_remote.png" alt="Tab Điều khiển - Node-RED Dashboard" width="460">
</p>

#### 3) Tab Thiết lập IR — Chọn hãng, Dò tự động & Học nút
Hỗ trợ nạp nhanh từ kho mã Universal (**Chọn hãng**), quét tìm mã tự động (**Dò tự động / AC Auto-Detect**) và học mã trực tiếp từ remote gốc (**Học nút**):
| Chọn hãng (Kho mã Universal) | Dò tự động (IR Scan) | Học nút từ remote gốc |
|:---:|:---:|:---:|
| <img src="docs/images/dashboard_ir_brand.png" alt="Tab Thiết lập IR - Chọn hãng" width="290"> | <img src="docs/images/dashboard_ir_scan.png" alt="Tab Thiết lập IR - Dò tự động" width="290"> | <img src="docs/images/dashboard_ir_learn.png" alt="Tab Thiết lập IR - Học nút" width="290"> |

#### 4) Tab Môi trường — Giám sát Nhiệt độ & Độ ẩm (DHT11)
Hiển thị bảng tổng quan cảm biến phòng, đồng hồ đo Gauge (Nhiệt độ °C, Độ ẩm %) và biểu đồ lịch sử biến thiên theo thời gian thực:
<p align="center">
  <img src="docs/images/dashboard_environment.png" alt="Tab Môi trường - Node-RED Dashboard" width="900">
</p>

#### 5) Tab Hệ thống & OTA — Cấu hình Wi-Fi & Cập nhật FOTA Anti-Brick
Hiển thị thông số hệ thống (`Heap`, `RSSI`, `FW`), cấu hình Wi-Fi từ xa và biểu mẫu cập nhật FOTA (hỗ trợ Single / Fleet OTA, kiểm tra SHA-256, thanh tiến độ thời gian thực):
<p align="center">
  <img src="docs/images/dashboard_system_ota.png" alt="Tab Hệ thống & OTA - Node-RED Dashboard" width="520">
</p>

### 7.2. Giao diện Web Cục bộ (`index.html` / `src/web_server.cpp` & `src/web_ui_assets.h`)
Được nén Gzip và nhúng trực tiếp vào bộ nhớ Flash (PROGMEM) của ESP32-C3, cho phép truy cập qua IP nội bộ hoặc Access Point `Universal-Smart-Remote` (mật khẩu mặc định `12345678`) để sử dụng đầy đủ tính năng điều khiển, học lệnh, tạo/xóa Profile và cấu hình Wi-Fi ngay cả khi mất Internet.

---

## 8. Cấu Trúc Mã Nguồn & Công Nghệ Sử Dụng

### 8.1. Cấu trúc thư mục dự án

```text
IOT_Smart_Remote/
├── platformio.ini              # Cấu hình PlatformIO, thư viện, Flash 4MB, phân vùng 2 slot OTA
├── nodered-flow.json           # Toàn bộ Flow và giao diện UI Dashboard cho Node-RED
├── index.html                  # Mã nguồn giao diện Web UI cục bộ (trước khi nén Gzip vào PROGMEM)
├── docs/
│   └── images/                 # Hình ảnh phần cứng thực tế và ảnh chụp Node-RED Dashboard
├── src/
│   ├── config.h                  # Định nghĩa chân GPIO, hằng số thời gian, thông số mạng & LED
│   ├── version.h                 # Khai báo phiên bản firmware (FW_VERSION)
│   ├── secrets.h.example         # Mẫu cấu hình Wi-Fi, MQTT Broker, tài khoản & CA Certificate
│   ├── app_state.h/.cpp          # Trạng thái toàn cục hệ thống, hàng đợi FreeRTOS & đồng bộ
│   ├── app_tasks.h/.cpp          # Điều phối 2 FreeRTOS Task (IR_Ctrl_Task & Sys_Net_Task)
│   ├── button_manager.h/.cpp     # Xử lý 6 nút bấm vật lý (ngắt ISR + OneButton click/hold)
│   ├── led_indicator.h/.cpp      # Điều khiển LED RGB WS2812 (trạng thái & tiến độ FOTA Fechner)
│   ├── ir_database.h/.cpp        # Kho mã Universal tích hợp (11 TV, 9 Quạt, 35 biến thể AC)
│   ├── ir_ac.h/.cpp              # Bộ giải mã/phát điều hòa Stateful & AC Auto-Detect
│   ├── ir_controller.h/.cpp      # Lõi thu/phát hồng ngoại (PWM 38kHz, RAW 700 mẫu, IR Scan)
│   ├── storage_manager.h/.cpp    # Lưu trữ Profiles/Slots trên LittleFS & cấu hình NVS
│   ├── dht_sensor.h/.cpp         # Đọc cảm biến nhiệt độ & độ ẩm DHT11 định kỳ
│   ├── network_manager.h/.cpp    # Mạng kép (STA + EMQX MQTT TLS 8883 <-> AP Fallback)
│   ├── ota_manager.h/.cpp        # Nạp HTTPS FOTA, xác thực SHA-256 & Auto-Rollback 180s
│   ├── web_ui_assets.h           # Dữ liệu nén Gzip PROGMEM của giao diện Web UI cục bộ
│   ├── web_server.h/.cpp         # ESPAsyncWebServer phục vụ Web UI cục bộ & API điều khiển
│   └── main.cpp                  # Điểm khởi động hệ thống, khởi tạo phần cứng & FreeRTOS Tasks
└── README.md                   # Báo cáo chi tiết dự án
```

### 8.2. Công nghệ sử dụng

* **Ngôn ngữ lập trình:** C++ (nền tảng Arduino / FreeRTOS trên ESP32-C3).
* **Môi trường phát triển:** PlatformIO (`espressif32@6.9.0`, board `esp32-c3-devkitm-1`).
* **Thư viện chính:** `IRremoteESP8266`, `PubSubClient`, `ArduinoJson` v7, `DHT sensor library`, `ESPAsyncWebServer`, `AsyncTCP`, `OneButton`.
* **Giao thức & Đám mây:** MQTT over TLS (Port 8883) trên EMQX Cloud, Node-RED Dashboard.
* **Lưu trữ & Bảo mật:** LittleFS + NVS (`Preferences`), HTTPS OTA + kiểm tra toàn vẹn `mbedtls/sha256`.

---

## 9. Hướng Dẫn Cài Đặt, Biên Dịch & Triển Khai

### 9.1. Cấu hình thông tin kết nối (`src/secrets.h`)
1. Tạo bản sao tệp `src/secrets.h.example` thành `src/secrets.h` (tệp `src/secrets.h` đã được loại trừ trong `.gitignore` để bảo mật thông tin).
2. Điền đầy đủ thông tin Wi-Fi, địa chỉ EMQX Broker, tài khoản MQTT và chứng chỉ Root CA (`EMQX_CA`).

### 9.2. Biên dịch và nạp Firmware qua PlatformIO
1. Mở thư mục dự án bằng Visual Studio Code đã cài đặt extension **PlatformIO IDE**.
2. Cắm mạch ESP32-C3 Super Mini qua cổng USB-C và chọn môi trường `esp32c3_emqx_online`.
3. Chạy lệnh biên dịch và nạp firmware:
   ```bash
   pio run -e esp32c3_emqx_online -t upload
   ```
4. Theo dõi log khởi động qua Serial Monitor ở tốc độ `115200` baud:
   ```bash
   pio device monitor -b 115200
   ```

### 9.3. Triển khai Node-RED Dashboard
1. Cài đặt Node-RED và package `node-red-dashboard`.
2. Import tệp `nodered-flow.json` vào Node-RED.
3. Mở node cấu hình `mqtt-broker` trong flow, nhập thông tin username/password MQTT và chứng chỉ TLS tương ứng với EMQX Cloud Broker, sau đó nhấn **Deploy**.
4. Truy cập giao diện điều khiển tại đường dẫn `http://<node-red-host>:1880/ui`.

---

## 10. Kết Quả Kiểm Thử Thực Tế (Test Cases & Results)

> **Ghi chú:** Phần kết quả quan sát thực tế và mốc thời gian đối chiếu đang được để trống và sẽ được cập nhật đầy đủ sau khi phân tích video demo sản phẩm.

### 10.1. Phần cứng & Chế độ Offline 6 nút bấm (Quạt điện mã không xác định tại nhà)

| Mã TC | Kịch bản kiểm thử | Điều kiện / Thao tác | Kết quả thực tế | Mốc video | Đánh giá |
|:---:|:---|:---|:---|:---:|:---:|
| `TC-01` | Khởi động mạch & Khóa `GPIO 1` | Cấp nguồn USB-C, quan sát LED RGB (`GPIO 10`) & Serial `115200` | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-02` | Dò mã tự động (`IR Scan`) cho quạt lạ | Chạy `IR Scan` trên Node-RED/Web UI hướng vào quạt điện | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-03` | Học mã từ remote gốc bằng nút cứng | Giữ `N0`–`N2` 1.5s, bấm remote gốc khi mắt thu bật nguồn `GPIO 8` | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-04` | Hủy chế độ học lệnh đang chờ | Giữ nút vào chế độ học rồi bấm nhanh nút bất kỳ (`CMD_STOP_ALL`) | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-05` | Điều khiển quạt Offline 100% | Ngắt Wi-Fi, bấm `N0`–`N4` phát xung qua 4 LED TSAL6100 + D882 | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-06` | Bền vững LittleFS & Chuyển Profile | Rút nguồn USB-C cắm lại kiểm tra mã đã học; bấm `FUNC (GPIO 0)` | *(Chờ cập nhật từ video)* | — | [ ] |

### 10.2. Chế độ AP Fallback & Giao diện Web UI cục bộ

| Mã TC | Kịch bản kiểm thử | Điều kiện / Thao tác | Kết quả thực tế | Mốc video | Đánh giá |
|:---:|:---|:---|:---|:---:|:---:|
| `TC-07` | Kích hoạt Wi-Fi AP Fallback | Giữ nút `FUNC (GPIO 0)` 3 giây (hoặc mất Wi-Fi/MQTT > 15s) | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-08` | Local Web UI tại `192.168.4.1` | Kết nối AP `Universal-Smart-Remote`, điều khiển quạt, sửa Profile, lưu Wi-Fi | *(Chờ cập nhật từ video)* | — | [ ] |

### 10.3. Cloud Node-RED Dashboard & Cảm biến DHT11

| Mã TC | Kịch bản kiểm thử | Điều kiện / Thao tác | Kết quả thực tế | Mốc video | Đánh giá |
|:---:|:---|:---|:---|:---:|:---:|
| `TC-09` | Kết nối EMQX MQTT TLS 8883 & Fleet UI | Theo dõi `Online`, `FW`, `RSSI`, `Heap`, `IP` và đổi tên thiết bị | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-10` | Cảm biến DHT11 (`GPIO 9`) thời gian thực | Hà hơi vào DHT11, quan sát Gauge & Line Chart trên Tab Môi trường | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-11` | Đồng bộ 2 chiều Cloud ↔ Thiết bị | Bấm điều khiển trên Node-RED và bấm đổi Profile/học nút trên mạch | *(Chờ cập nhật từ video)* | — | [ ] |

### 10.4. Cơ chế Cập nhật FOTA Chống Biến Thành Cục Gạch (Anti-Brick)

| Mã TC | Kịch bản kiểm thử | Điều kiện / Thao tác | Kết quả thực tế | Mốc video | Đánh giá |
|:---:|:---|:---|:---|:---:|:---:|
| `TC-12` | FOTA thành công qua HTTPS + SHA-256 | Nhập đúng URL `.bin` & SHA-256, quan sát LED Fechner & LittleFS sau reboot | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-13` | Chặn file lỗi khi sai mã SHA-256 | Cố tình sửa sai 1 ký tự SHA-256, kích hoạt OTA và kiểm tra phiên bản | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-14` | Mất nguồn giữa chừng khi đang nạp | Rút cáp USB-C khi LED Cyan đang tải dở rồi cắm lại kiểm tra boot | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-15` | Auto-Rollback sau 180s khi lỗi MQTT | Nạp firmware đổi sai `MQTT_PORT` (`8884`), chờ hết 180s kiểm tra hoàn nguyên | *(Chờ cập nhật từ video)* | — | [ ] |

### 10.5. Kiểm thử Điều hòa thực tế tại phòng học

| Mã TC | Kịch bản kiểm thử | Điều kiện / Thao tác | Kết quả thực tế | Mốc video | Đánh giá |
|:---:|:---|:---|:---|:---:|:---:|
| `TC-16` | Tự động nhận diện hãng (`AC Auto-Detect`) | Bật nhận diện 15s và bấm remote điều hòa gốc vào mắt thu VS1838B | *(Chờ cập nhật từ video)* | — | [ ] |
| `TC-17` | Điều khiển điều hòa Stateful thực tế | Hướng 4 LED TSAL6100 + D882 lên dàn lạnh, test `ON/OFF`, nhiệt độ, đảo gió | *(Chờ cập nhật từ video)* | — | [ ] |

---

## 11. Bảng Thông Số Kỹ Thuật Dự Án

| Thông số | Giá trị thực tế đạt được | Ghi chú kỹ thuật |
|:---|:---|:---|
| **Tần số xung nhịp CPU** | 160 MHz | Vi xử lý 32-bit RISC-V Single-Core |
| **Mức chiếm dụng bộ nhớ RAM** | ~40 KB (~12.9% tổng dung lượng) | Bộ nhớ heap tự do luôn duy trì ổn định |
| **Phân vùng bộ nhớ Flash** | 4MB Flash (`min_spiffs.csv`) | Gồm `app0` (1.9MB), `app1` (1.9MB), LittleFS (192KB) |
| **Tần số sóng mang phát IR** | 38 kHz (Chu kỳ xung 50% duty cycle) | Tương thích hầu hết các thiết bị điện dân dụng |
| **Cự ly điều khiển hồng ngoại** | 7 đến 10 mét | Cụm 4 LED TSAL6100 5mm lái qua mạch đệm D882 |
| **Dung lượng đệm xung RAW** | 700 mẫu thời gian xung | Thu nhận toàn vẹn khung dữ liệu điều hòa đa byte |
| **Số lượng Profile hỗ trợ** | Tối đa 10 Profile x 5 nút lệnh | Lưu trữ bền vững trên LittleFS (`/profiles.json`) |
| **Nguồn điện cấp hoạt động** | 5V DC (Cổng USB-C) / 3.3V System | Tích hợp IC ổn áp trên mạch Super Mini |
| **Độ trễ điều khiển qua Cloud** | Dưới 120 ms | Đo đạc qua kết nối Wi-Fi tiêu chuẩn |

---

## 12. Khả Năng Ứng Dụng Thực Tế & Lộ Trình Phát Triển

### 12.1. Khả năng ứng dụng thực tế
* **Nâng cấp nhà thông minh chi phí thấp:** Kết nối các thiết bị điện gia dụng truyền thống vào hệ sinh thái điều khiển thông minh mà không cần thay thế thiết bị gốc.
* **Tự động hóa phòng khách và phòng ngủ:** Thiết lập kịch bản tự động bật điều hòa hoặc quạt khi nhiệt độ từ cảm biến DHT11 vượt ngưỡng cài đặt trên Node-RED.
* **Quản lý thiết bị tập trung trong trường học và cơ quan:** Quản trị viên dễ dàng kiểm soát máy chiếu, quạt và điều hòa tại các phòng học/văn phòng từ xa thông qua tính năng Fleet Management và Fleet OTA.

### 12.2. Kế hoạch & lộ trình phát triển tương lai
- [ ] **Mở rộng giao thức chuẩn Matter / Apple HomeKit:** Tích hợp tương thích trực tiếp với Home Assistant và Google Home.
- [ ] **Tối ưu hóa chế độ ngủ sâu (Deep Sleep):** Kết hợp cảm biến chuyển động PIR để đánh thức vi điều khiển, hướng tới thiết kế chạy pin sạc.
- [ ] **Cấu hình mạng không chạm (BLE Provisioning):** Bổ sung tính năng quét mã QR hoặc cấu hình Wi-Fi qua Bluetooth Low Energy.
- [ ] **Thiết kế vỏ hộp in 3D chuyên dụng:** Thiết kế vỏ bảo vệ thẩm mỹ cao tích hợp cụm phát hồng ngoại góc rộng 360 độ.
