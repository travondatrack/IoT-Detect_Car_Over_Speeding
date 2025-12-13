# 🚗 Esys Overspeed Detection Dashboard

Hệ thống giám sát và phát hiện vi phạm tốc độ thời gian thực cho phương tiện giao thông, sử dụng AI để nhận diện biển số xe và phân tích dữ liệu.

![Dashboard](https://img.shields.io/badge/Status-Active-success)
![Python](https://img.shields.io/badge/Python-3.8+-blue)
![Flask](https://img.shields.io/badge/Flask-2.0+-green)
![MySQL](https://img.shields.io/badge/MySQL-8.0+-orange)
![License](https://img.shields.io/badge/License-MIT-yellow)

## 📋 Mục lục

- [Tổng quan](#-tổng-quan)
- [Tính năng](#-tính-năng)
- [Công nghệ sử dụng](#-công-nghệ-sử-dụng)
- [Kiến trúc hệ thống](#-kiến-trúc-hệ-thống)
- [Cài đặt](#-cài-đặt)
- [Sử dụng](#-sử-dụng)
- [API Documentation](#-api-documentation)
- [Cấu trúc thư mục](#-cấu-trúc-thư-mục)
- [Screenshots](#-screenshots)
- [Đóng góp](#-đóng-góp)
- [Tác giả](#-tác-giả)
- [License](#-license)

## 🎯 Tổng quan

**Esys Overspeed Detection Dashboard** là một hệ thống toàn diện để giám sát và quản lý vi phạm tốc độ của phương tiện giao thông. Hệ thống sử dụng AI để nhận diện biển số xe, phát hiện vượt tốc độ, và cung cấp giao diện web trực quan để phân tích dữ liệu.

### Mục tiêu dự án

- ✅ Phát hiện tự động các phương tiện vi phạm tốc độ
- ✅ Nhận diện biển số xe bằng AI (YOLOv8 + EasyOCR)
- ✅ Cung cấp dashboard trực quan để giám sát thời gian thực
- ✅ Phân tích thống kê và xuất báo cáo
- ✅ Chatbot AI hỗ trợ truy vấn dữ liệu

## ✨ Tính năng

### 🎛️ Dashboard Tổng quan

- **Thống kê thời gian thực**: Tổng số xe, xe vượt tốc độ, tốc độ trung bình
- **Trạng thái hệ thống**: Online status, clock hiển thị thời gian
- **Dark mode**: Chế độ tối bảo vệ mắt
- **Xuất dữ liệu**: Export PDF/CSV cho báo cáo

### 🚙 Danh sách xe

- **Tìm kiếm**: Tìm kiếm theo biển số, loại xe
- **Bộ lọc**: Lọc theo trạng thái (Tất cả / Bình thường / Vượt tốc độ)
- **Popup thông báo**: Cảnh báo popup tự động khi có xe mới vượt tốc độ được cập nhật từ DB
  - Hiển thị thông tin chi tiết: biển số, tốc độ, loại xe, màu sắc, thời gian
  - Hiển thị hình ảnh vi phạm (nếu có)
  - Hiệu ứng động, âm thanh cảnh báo
  - Tự động đóng sau 10 giây hoặc đóng thủ công
  - Xem chi tiết xe từ popup
- **Thông tin chi tiết**: Biển số, tốc độ, màu xe, loại xe, thời gian
- **Xem ảnh**: Hiển thị ảnh phương tiện bị phát hiện
- **Xuất danh sách**: Export PDF/CSV

### 📊 Phân tích vi phạm

- **Biểu đồ theo giờ**: Thống kê vi phạm theo 24 khung giờ
- **Tổng kết**: Tổng vi phạm, giờ cao điểm
- **Xuất phân tích**: Export PDF/CSV

### 🗺️ Bản đồ

- **Hiển thị vị trí**: Vị trí các phương tiện trên bản đồ (Leaflet)
- **Điều khiển**: Center map, fullscreen mode
- **Tích hợp**: Leaflet.js với OpenStreetMap

### 🤖 Chatbot AI

- **Trợ lý thông minh**: Powered by Groq AI (LLaMA 3.3 70B)
- **Truy vấn dữ liệu**: Hỏi về thống kê, xe, vi phạm
- **Chat widget**: Floating button ở góc màn hình
- **Tab riêng**: Section chatbot độc lập

### 🔔 Thông báo

- **Cảnh báo thời gian thực**: Thông báo khi có xe vượt tốc độ
- **Quản lý**: Xóa từng thông báo hoặc xóa tất cả
- **Trực quan**: Icon, màu sắc phân biệt mức độ

### 📄 Xuất báo cáo

- **PDF Export**: Báo cáo chuyên nghiệp với jsPDF
- **CSV Export**: Dữ liệu Excel-ready với UTF-8 BOM
- **Tự động đặt tên**: Timestamp trong tên file

## 🛠 Công nghệ sử dụng

### Frontend

- **HTML5**: Cấu trúc trang web
- **CSS3**: Styling, animations, responsive design
- **JavaScript ES6**: Logic frontend
- **Chart.js**: Biểu đồ phân tích
- **Leaflet.js**: Bản đồ tương tác
- **Font Awesome**: Icons
- **jsPDF**: Xuất PDF
- **jsPDF-AutoTable**: Tạo bảng trong PDF

### Backend

- **Python 3.8+**: Ngôn ngữ lập trình chính
- **Flask**: Web framework cho REST API
- **Flask-CORS**: Cross-Origin Resource Sharing
- **MySQL Connector**: Database driver với connection pooling

### AI & Machine Learning

- **YOLOv8**: Object detection (nhận diện xe)
- **EasyOCR**: Optical Character Recognition (đọc biển số)
- **Groq AI**: LLaMA 3.3 70B Versatile (chatbot)
- **OpenCV**: Xử lý ảnh
- **Ultralytics**: YOLOv8 framework

### Database & Infrastructure

- **MySQL 8.0+**: Database (Aiven Cloud)
- **Ngrok**: Server tunneling cho remote access
- **Connection Pooling**: Tối ưu hiệu suất database

## 🏗 Kiến trúc hệ thống

```
┌─────────────────┐
│   ESP32 Camera  │ ──(capture)──┐
└─────────────────┘               │
                                  ▼
┌─────────────────────────────────────────┐
│         YOLOv8 Detection Engine         │
│  • Nhận diện xe                         │
│  • Đo tốc độ                            │
│  • EasyOCR đọc biển số                  │
└─────────────────────────────────────────┘
                  │
                  ▼
┌─────────────────────────────────────────┐
│      MySQL Database (Aiven Cloud)       │
│  • vehicle_logs table                   │
│  • Lưu trữ: biển số, tốc độ, ảnh, ...  │
└─────────────────────────────────────────┘
                  │
        ┌─────────┴─────────┐
        ▼                   ▼
┌──────────────┐    ┌──────────────┐
│ Flask API    │    │ Chatbot API  │
│ (Port 5000)  │    │ (Port 5001)  │
│ • /vehicles  │    │ • Groq AI    │
│ • /stats     │    │ • LLaMA 3.3  │
│ • /violations│    └──────────────┘
└──────────────┘
        │
        ▼
┌─────────────────────────────────────────┐
│         Web Dashboard (Frontend)        │
│  • Dashboard • Car List • Analytics     │
│  • Map • Chatbot • Notifications        │
└─────────────────────────────────────────┘
```

## 📦 Cài đặt

### Yêu cầu hệ thống

- Python 3.8 trở lên
- MySQL 8.0 trở lên (hoặc cloud MySQL)
- Node.js (tùy chọn, cho dev tools)
- Web browser hiện đại (Chrome, Firefox, Edge)

### Bước 1: Clone repository

```bash
git clone https://github.com/your-username/iot-car-dashboard.git
cd iot-car-dashboard/dashboard
```

### Bước 2: Cài đặt Python dependencies

```bash
cd Backend
pip install -r requirements.txt
```

**Nội dung `requirements.txt`:**

```
opencv-python
easyocr
numpy
flask
flask-cors
ultralytics
mysql-connector-python
requests
groq
```

### Bước 3: Cấu hình Database

**Tạo database và table:**

```sql
CREATE DATABASE traffic_system;
USE traffic_system;

CREATE TABLE vehicle_logs (
    id INT AUTO_INCREMENT PRIMARY KEY,
    date DATETIME NOT NULL,
    speed FLOAT NOT NULL,
    is_overspeed TINYINT(1) DEFAULT 0,
    color VARCHAR(50),
    type VARCHAR(50),
    license_plate VARCHAR(20),
    image_path VARCHAR(255),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Index cho tối ưu query
CREATE INDEX idx_date ON vehicle_logs(date);
CREATE INDEX idx_overspeed ON vehicle_logs(is_overspeed);
```

**Cấu hình kết nối trong `api_server.py`:**

```python
DB_CONFIG = {
    'host': 'your-mysql-host.com',
    'port': 3306,
    'user': 'your_username',
    'password': 'your_password',
    'database': 'traffic_system',
    'ssl_disabled': True,
    'charset': 'utf8mb4',
    'use_unicode': True,
    'autocommit': True
}
```

### Bước 4: Cấu hình Groq AI

**Lấy API key từ [Groq Console](https://console.groq.com)**

**Cập nhật trong `chatbot.py`:**

```python
GROQ_API_KEY = "your_groq_api_key_here"
```

### Bước 5: Khởi động servers

**Terminal 1 - API Server:**

```bash
cd Backend
python api_server.py
```

**Terminal 2 - Chatbot Server:**

```bash
cd Backend
python chatbot.py
```

### Bước 6: Mở Dashboard

Mở file `index.html` trong trình duyệt hoặc sử dụng Live Server:

```bash
# Nếu dùng VS Code với Live Server extension
# Nhấp chuột phải vào index.html -> Open with Live Server

# Hoặc dùng Python HTTP Server
python -m http.server 8000
# Truy cập: http://localhost:8000
```

## 🚀 Sử dụng

### Khởi động hệ thống

1. **Khởi động MySQL database**
2. **Chạy API Server** (port 5000)
3. **Chạy Chatbot Server** (port 5001)
4. **Mở Dashboard** trong browser

### Sử dụng Dashboard

#### Tab Dashboard

- Xem tổng quan thống kê
- Nhấn **Làm mới** để cập nhật dữ liệu
- Nhấn **Xuất PDF** hoặc **Xuất CSV** để tải báo cáo

#### Tab Danh sách xe

- Tìm kiếm xe theo biển số
- Lọc theo trạng thái (Bình thường/Vượt tốc độ)
- Nhấn **Xem ảnh** để xem ảnh phương tiện
- Xuất danh sách PDF/CSV

#### Tab Phân tích

- Xem biểu đồ vi phạm theo giờ
- Nhận diện giờ cao điểm
- Xuất phân tích PDF/CSV

#### Tab Chatbot

- Gõ câu hỏi về xe, tốc độ, vi phạm
- Ví dụ: "Có bao nhiêu xe vượt tốc độ hôm nay?"
- AI sẽ trả lời dựa trên dữ liệu thực

#### Tab Bản đồ

- Xem vị trí các phương tiện
- Nhấn **Center Map** để về vị trí mặc định
- Nhấn **Fullscreen** để xem toàn màn hình

### Sử dụng Dark Mode

Nhấn icon 🌙 ở header để bật/tắt chế độ tối.

## 📡 API Documentation

### Base URL

```
http://localhost:5000/api
```

### Endpoints

#### 1. Lấy danh sách phương tiện

```http
GET /api/vehicles
```

**Response:**

```json
{
  "status": "success",
  "data": [
    {
      "id": 1,
      "date": "2025-12-06T14:30:00",
      "speed": 65.5,
      "is_overspeed": 1,
      "color": "Đỏ",
      "type": "Sedan",
      "license_plate": "29A-12345",
      "image_path": "/images/car_001.jpg"
    }
  ]
}
```

#### 2. Lấy thống kê

```http
GET /api/stats
```

**Response:**

```json
{
  "status": "success",
  "data": {
    "total_vehicles": 150,
    "overspeed_count": 45,
    "avg_speed": 48.3
  }
}
```

#### 3. Lấy danh sách vi phạm

```http
GET /api/violations
```

**Response:**

```json
{
  "status": "success",
  "data": [
    {
      "id": 1,
      "date": "2025-12-06T14:30:00",
      "speed": 75.0,
      "license_plate": "29A-99999",
      "image_path": "/images/violation_001.jpg"
    }
  ]
}
```

### Chatbot API

#### Base URL

```
http://localhost:5001/api
```

#### Chat endpoint

```http
POST /api/chat
Content-Type: application/json

{
  "message": "Có bao nhiêu xe vượt tốc độ?"
}
```

**Response:**

```json
{
  "status": "success",
  "response": "Hiện có 45 xe vượt tốc độ trong hệ thống.",
  "model": "llama-3.3-70b-versatile"
}
```

## 📁 Cấu trúc thư mục

```
dashboard/
├── Backend/
│   ├── api_server.py          # Flask REST API server
│   ├── chatbot.py             # Chatbot với Groq AI
│   ├── requirements.txt       # Python dependencies
│   ├── yolov8n.pt            # YOLOv8 model weights
│   └── test_esp32/
│       └── fake_esp32.py     # ESP32 simulator
├── index.html                 # Main dashboard page
├── script.js                  # Frontend JavaScript logic
├── style.css                  # Styling và dark mode
├── yolov8n.pt                # YOLOv8 model (frontend copy)
└── README.md                  # Documentation
```

## 📸 Screenshots

### Dashboard Tổng quan (Light Mode)

```
┌────────────────────────────────────────────────────┐
│  🚗 Esys Overspeed Detection Dashboard      🌙     │
├────────────────────────────────────────────────────┤
│  📊 Tổng số xe: 150   ⚠️ Vượt tốc độ: 45         │
│  📈 Tốc độ TB: 48.3 km/h   ⏰ 14:30:25           │
└────────────────────────────────────────────────────┘
```

### Dashboard (Dark Mode)

```
┌────────────────────────────────────────────────────┐
│  🚗 Esys Overspeed Detection Dashboard      ☀️     │
│  [Dark theme với màu tối bảo vệ mắt]              │
└────────────────────────────────────────────────────┘
```

## 🤝 Đóng góp

Chúng tôi hoan nghênh mọi đóng góp! Để đóng góp:

1. Fork repository
2. Tạo branch mới (`git checkout -b feature/AmazingFeature`)
3. Commit changes (`git commit -m 'Add some AmazingFeature'`)
4. Push to branch (`git push origin feature/AmazingFeature`)
5. Mở Pull Request

### Quy tắc đóng góp

- Code phải tuân thủ PEP 8 (Python)
- Sử dụng ES6+ cho JavaScript
- Comment code bằng tiếng Việt hoặc tiếng Anh
- Test kỹ trước khi push

## 👥 Tác giả

**Team ESYS**

- **Thanh** - Backend Developer & AI Integration
- **Tinh** - Frontend Developer & UI/UX Design
- **Huy** - Database & System Architecture

## 📧 Liên hệ

- **Email**: esys.team@example.com
- **GitHub**: [github.com/esys-team](https://github.com/esys-team)
- **Website**: [esys-dashboard.com](https://esys-dashboard.com)

## 🙏 Lời cảm ơn

- [YOLOv8](https://github.com/ultralytics/ultralytics) - Object detection framework
- [EasyOCR](https://github.com/JaidedAI/EasyOCR) - OCR engine
- [Groq](https://groq.com/) - AI inference engine
- [Chart.js](https://www.chartjs.org/) - Beautiful charts
- [Leaflet](https://leafletjs.com/) - Interactive maps
- [Aiven](https://aiven.io/) - Managed MySQL cloud database

## 📄 License

Dự án này được phân phối dưới giấy phép **MIT License**. Xem file `LICENSE` để biết thêm chi tiết.

---

## 🔮 Roadmap

### Phiên bản tương lai

- [ ] **v2.0**: Real-time video streaming
- [ ] **v2.1**: Mobile app (React Native)
- [ ] **v2.2**: Multi-camera support
- [ ] **v2.3**: Advanced analytics (ML predictions)
- [ ] **v2.4**: Email/SMS notifications
- [ ] **v2.5**: User authentication & roles
- [ ] **v3.0**: Cloud deployment (AWS/Azure)

---

## ⚙️ Troubleshooting

### Lỗi kết nối database

```python
# Kiểm tra DB_CONFIG trong api_server.py
# Đảm bảo host, port, user, password đúng
# Test connection: mysql -h host -P port -u user -p
```

### Lỗi CORS

```python
# Đảm bảo flask-cors đã được cài đặt
pip install flask-cors

# Trong api_server.py:
from flask_cors import CORS
CORS(app)
```

### Chatbot không hoạt động

```python
# Kiểm tra Groq API key
# Đảm bảo đã cài đặt: pip install groq
# Test API key tại: https://console.groq.com
```

### Map không hiển thị

```javascript
// Kiểm tra Leaflet CDN trong index.html
// Đảm bảo có kết nối internet
// Mở DevTools console xem lỗi
```

---

**Made with ❤️ by Team ESYS**

_© 2025 ESYS Detect Car Overspeed Dashboard | From Thanh, Tinh, Huy_
