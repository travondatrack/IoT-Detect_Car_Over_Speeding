import os
import requests
from flask import Flask, request, jsonify
from datetime import datetime

# --- CẤU HÌNH ---
# Địa chỉ Ngrok Server đích
NGROK_URL = "http://unexpeditious-vasoinhibitory-tameika.ngrok-free.dev/upload"
# Thư mục lưu ảnh trên máy tính
SAVE_FOLDER = "captured_images"

app = Flask(__name__)

# Tạo thư mục nếu chưa có
if not os.path.exists(SAVE_FOLDER):
    os.makedirs(SAVE_FOLDER)

def upload_to_ngrok(image_path, speed):
    """Hàm gửi dữ liệu lên Ngrok"""
    try:
        print(f"--> Đang chuyển tiếp lên Ngrok: {NGROK_URL}")
        files = {'imageFile': open(image_path, 'rb')}
        data = {'speed': speed}
        # Gửi request lên Ngrok (Code Python PC xử lý HTTPS rất tốt)
        response = requests.post(NGROK_URL, files=files, data=data)
        print(f"--> Kết quả Ngrok: {response.status_code} - {response.text}")
    except Exception as e:
        print(f"!!! Lỗi gửi Ngrok: {e}")

@app.route('/local_upload', methods=['POST'])
def receive_from_esp32():
    """Nhận dữ liệu từ ESP32 qua mạng LAN"""
    try:
        # 1. Lấy dữ liệu từ ESP32
        if 'imageFile' not in request.files:
            return jsonify({"status": "error", "msg": "No image file"}), 400
        
        file = request.files['imageFile']
        speed = request.form.get('speed', '0.0')
        
        # 2. Lưu ảnh vào thư mục máy tính
        filename = f"esp32_{datetime.now().strftime('%Y%m%d_%H%M%S')}.jpg"
        filepath = os.path.join(SAVE_FOLDER, filename)
        file.save(filepath)
        print(f"\n[v] Đã nhận ảnh từ ESP32: {filepath} | Tốc độ: {speed}")

        # 3. Gửi lên Ngrok ngay lập tức
        upload_to_ngrok(filepath, speed)

        return jsonify({"status": "ok", "local_path": filepath}), 200

    except Exception as e:
        print(f"Lỗi Server Local: {e}")
        return jsonify({"status": "error", "msg": str(e)}), 500

if __name__ == '__main__':
    # Chạy trên tất cả các IP của máy (0.0.0.0) cổng 5000
    print(f"Bridge Server đang chạy... Đang lắng nghe ESP32...")
    print(f"Ảnh sẽ được lưu tại: {os.path.abspath(SAVE_FOLDER)}")
    app.run(host='0.0.0.0', port=5000)