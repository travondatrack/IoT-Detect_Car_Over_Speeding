# 🚀 Hướng Dẫn Deploy IoT Car Dashboard lên Render

## 📋 Mục Lục

1. [Chuẩn Bị](#chuẩn-bị)
2. [Cấu Trúc Project](#cấu-trúc-project)
3. [Deploy Backend (Python Flask)](#deploy-backend-python-flask)
4. [Deploy Frontend (Static Site)](#deploy-frontend-static-site)
5. [Cấu Hình CORS và Environment Variables](#cấu-hình-cors-và-environment-variables)
6. [Kiểm Tra và Test](#kiểm-tra-và-test)
7. [Troubleshooting](#troubleshooting)

---

## 🔧 Chuẩn Bị

### 1. Tài Khoản Render

- Truy cập [render.com](https://render.com)
- Đăng ký/Đăng nhập bằng GitHub account

### 2. Push Code lên GitHub

```bash
# Khởi tạo Git (nếu chưa có)
git init

# Add tất cả files
git add .

# Commit
git commit -m "Initial commit for Render deployment"

# Tạo repository trên GitHub và push
git remote add origin https://github.com/YOUR_USERNAME/iot-car-dashboard.git
git branch -M main
git push -u origin main
```

### 3. Files Đã Được Tạo

✅ `Backend/requirements.txt` - Python dependencies  
✅ `.gitignore` - Bảo vệ sensitive data  
✅ `render.yaml` - Blueprint cho Render  
✅ `.env.example` - Template cho environment variables

---

## 📁 Cấu Trúc Project

```
IoT-Car/dashboard/
├── index.html              # Frontend
├── style.css              # Styles
├── script.js              # Frontend logic
├── README.md
├── .gitignore
├── render.yaml            # Render configuration
├── .env.example           # Template env vars
└── Backend/
    ├── backend.py         # Flask API server
    └── requirements.txt   # Python dependencies
```

---

## 🐍 Deploy Backend (Python Flask)

### Bước 1: Tạo Web Service trên Render

1. Đăng nhập vào [Render Dashboard](https://dashboard.render.com)
2. Click **"New +"** → Chọn **"Web Service"**
3. Connect GitHub repository của bạn
4. Điền thông tin:

**Basic Settings:**

```
Name: iot-car-backend
Region: Singapore (hoặc region gần nhất)
Branch: main
Root Directory: (để trống)
```

**Build & Deploy:**

```
Runtime: Python 3
Build Command: cd Backend && pip install -r requirements.txt
Start Command: cd Backend && gunicorn backend:app
```

### Bước 2: Cấu Hình Environment Variables

Vào tab **"Environment"** và thêm các biến sau:

```
DB_HOST=car-overspeeding-detection-project-anhmapbmt123.k.aivencloud.com
DB_PORT=23612
DB_USER=avnadmin
DB_PASSWORD=AVNS_c_wy4wbAvAe5hGNC2OX
DB_NAME=traffic_system
GROQ_API_KEY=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
```

### Bước 3: Deploy

1. Click **"Create Web Service"**
2. Render sẽ tự động build và deploy
3. Đợi khoảng 2-5 phút
4. URL backend sẽ có dạng: `https://iot-car-backend.onrender.com`

### Bước 4: Test Backend

```bash
# Test API status
curl https://iot-car-backend.onrender.com/api/status

# Test vehicles endpoint
curl https://iot-car-backend.onrender.com/api/vehicles
```

---

## 🌐 Deploy Frontend (Static Site)

### Bước 1: Tạo Static Site

1. Trong Render Dashboard, click **"New +"** → **"Static Site"**
2. Chọn cùng GitHub repository
3. Điền thông tin:

**Basic Settings:**

```
Name: iot-car-dashboard
Region: Singapore
Branch: main
Root Directory: (để trống)
```

**Build Settings:**

```
Build Command: (để trống hoặc echo "No build needed")
Publish Directory: .
```

### Bước 2: Cập Nhật API URL trong Frontend

Mở file `script.js` và tìm dòng định nghĩa API URL (thường ở đầu file):

```javascript
// Thay đổi từ:
const API_URL = "http://localhost:5000/api";

// Thành:
const API_URL = "https://iot-car-backend.onrender.com/api";
```

**QUAN TRỌNG:** Commit và push thay đổi này lên GitHub:

```bash
git add script.js
git commit -m "Update API URL for production"
git push
```

### Bước 3: Deploy

1. Click **"Create Static Site"**
2. Render sẽ deploy
3. URL frontend sẽ có dạng: `https://iot-car-dashboard.onrender.com`

---

## ⚙️ Cấu Hình CORS và Environment Variables

### Cập Nhật CORS trong Backend

Backend đã được cấu hình với `flask-cors` để chấp nhận requests từ frontend. Nếu cần giới hạn origins:

```python
# Trong backend.py
from flask_cors import CORS

# Giới hạn CORS cho domain cụ thể
CORS(app, resources={
    r"/api/*": {
        "origins": ["https://iot-car-dashboard.onrender.com"]
    }
})
```

### Environment Variables Best Practices

**⚠️ QUAN TRỌNG:**

- KHÔNG commit file `.env` vào Git
- Sử dụng `.env.example` làm template
- Cập nhật environment variables trên Render Dashboard

---

## 🧪 Kiểm Tra và Test

### 1. Test Backend Endpoints

```bash
# Status check
curl https://iot-car-backend.onrender.com/api/status

# Get vehicles
curl https://iot-car-backend.onrender.com/api/vehicles

# Get statistics
curl https://iot-car-backend.onrender.com/api/stats

# Get violations
curl https://iot-car-backend.onrender.com/api/violations
```

### 2. Test Frontend

1. Mở `https://iot-car-dashboard.onrender.com` trên browser
2. Kiểm tra Developer Console (F12) xem có lỗi không
3. Test các chức năng:
   - ✅ Dashboard load dữ liệu
   - ✅ Bản đồ hiển thị
   - ✅ Chatbot hoạt động
   - ✅ Export PDF

### 3. Test Database Connection

Kiểm tra logs trên Render:

```
--- [INIT] Connection pool created ---
--- [INIT] Database connection OK ---
```

---

## 🐛 Troubleshooting

### Issue 1: TypeError - Client.**init**() got an unexpected keyword argument 'proxies'

**Nguyên nhân:** Xung đột version giữa `groq` và `httpx`

**Lỗi đầy đủ:**

```
TypeError: Client.__init__() got an unexpected keyword argument 'proxies'
```

**Giải pháp:**

**Cách 1 (Khuyến nghị):** Cập nhật `requirements.txt` với versions tương thích:

```txt
Flask==3.0.0
flask-cors==4.0.0
mysql-connector-python==8.2.0
groq==0.11.0
httpx==0.27.0
gunicorn==21.2.0
python-dotenv==1.0.0
```

**Cách 2:** Sử dụng latest versions:

```bash
cd Backend
pip install --upgrade groq httpx
pip freeze > requirements.txt
```

**Cách 3:** Pin cụ thể versions nếu vẫn lỗi:

```txt
groq>=0.11.0
httpx>=0.27.0,<1.0.0
```

Sau khi cập nhật, commit và push lên GitHub để Render redeploy:

```bash
git add Backend/requirements.txt
git commit -m "Fix groq/httpx compatibility issue"
git push
```

### Issue 2: Backend không start

**Nguyên nhân:** Thiếu dependencies hoặc sai path

**Giải pháp:**

1. Kiểm tra `requirements.txt` có đầy đủ
2. Đảm bảo Start Command: `cd Backend && gunicorn backend:app`
3. Xem logs trên Render Dashboard

### Issue 3: Database connection failed

**Nguyên nhân:** Environment variables chưa đúng

**Giải pháp:**

1. Kiểm tra lại các biến DB_HOST, DB_PORT, DB_USER, DB_PASSWORD, DB_NAME
2. Test connection từ local trước
3. Kiểm tra firewall/whitelist IP của database

### Issue 4: CORS Error

**Nguyên nhân:** Backend không chấp nhận requests từ frontend domain

**Giải pháp:**

```python
# Trong backend.py
CORS(app, resources={r"/api/*": {"origins": "*"}})  # Allow all (dev)
# Hoặc
CORS(app, resources={r"/api/*": {"origins": ["https://iot-car-dashboard.onrender.com"]}})  # Production
```

### Issue 5: Frontend không gọi được API

**Nguyên nhân:** API_URL chưa được cập nhật trong `script.js`

**Giải pháp:**

1. Mở `script.js`
2. Tìm và thay `API_URL` thành URL backend trên Render
3. Commit và push
4. Redeploy frontend

### Issue 6: Free tier sleep

**Nguyên nhân:** Render free tier ngủ sau 15 phút không hoạt động

**Giải pháp:**

1. Upgrade lên paid plan ($7/month)
2. Hoặc sử dụng service như UptimeRobot để ping định kỳ
3. Chấp nhận cold start ~30s khi truy cập lần đầu

---

## 📊 Monitoring và Logs

### Xem Logs Real-time

1. Vào Render Dashboard
2. Chọn service (backend hoặc frontend)
3. Click tab **"Logs"**
4. Xem real-time logs

### Health Check

Backend có endpoint `/api/status` để monitor:

```json
{
  "message": "API is running",
  "status": "running"
}
```

---

## 🎯 Production Checklist

- ✅ Environment variables đã set đúng
- ✅ Database connection tested
- ✅ API URL trong frontend đã update
- ✅ CORS configured properly
- ✅ `.gitignore` có `.env`
- ✅ `debug=False` trong production
- ✅ HTTPS enabled (mặc định trên Render)
- ✅ Health check endpoint works

---

## 💡 Tips

1. **Free Tier Limitations:**

   - Backend ngủ sau 15 phút không hoạt động
   - 750 giờ free mỗi tháng
   - Cold start ~30s

2. **Performance:**

   - Chọn region gần users (Singapore cho VN)
   - Enable caching nếu cần
   - Optimize database queries

3. **Security:**

   - Luôn dùng HTTPS
   - Giữ API keys trong Environment Variables
   - Giới hạn CORS origins trong production
   - Không hardcode passwords trong code

4. **Auto Deploy:**
   - Mỗi lần push lên GitHub, Render tự động redeploy
   - Kiểm tra logs để đảm bảo deploy thành công

---

## 📞 Support

Nếu gặp vấn đề:

1. Xem logs trên Render Dashboard
2. Kiểm tra [Render Docs](https://render.com/docs)
3. Test local trước khi deploy
4. Kiểm tra GitHub repository structure

---

## 🎉 Hoàn Thành!

Ứng dụng của bạn đã được deploy thành công lên Render:

- 🔧 **Backend API:** `https://iot-car-backend.onrender.com`
- 🌐 **Frontend Dashboard:** `https://iot-car-dashboard.onrender.com`

Happy deploying! 🚀
