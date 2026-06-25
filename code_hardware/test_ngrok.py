import cv2
import easyocr
import numpy as np
from flask import Flask, request, jsonify
from flask_cors import CORS
from datetime import datetime
import os
from ultralytics import YOLO
import mysql.connector
import requests
import base64
from dotenv import load_dotenv
import google.generativeai as genai

# ================= CẤU HÌNH HỆ THỐNG =================
load_dotenv()

# --- GITHUB CONFIG ---
GITHUB_TOKEN = os.getenv("GITHUB_TOKEN")
GITHUB_REPO_OWNER = os.getenv("GITHUB_REPO_OWNER", "your-github-username")
GITHUB_REPO_NAME = os.getenv("GITHUB_REPO_NAME", "your-repo-name")
GITHUB_BASE_PATH = "traffic-system"
GITHUB_BRANCH = "main"

# --- DB CONFIG ---
DB_CONFIG = {
    'host': os.getenv("DB_HOST", 'localhost'),
    'port': int(os.getenv("DB_PORT", 3306)),
    'user': os.getenv("DB_USER", 'root'),
    'password': os.getenv("DB_PASSWORD", ''),
    'database': os.getenv("DB_NAME", 'traffic_system'),
    'ssl_disabled': False,
    'charset': 'utf8mb4',
    'use_unicode': True,
    'autocommit': True
}

SPEED_LIMIT = 5 
app = Flask(__name__)
CORS(app)
OUTPUT_FOLDER = "anh_vi_pham_local_temp"
os.makedirs(OUTPUT_FOLDER, exist_ok=True)

print("--- [INIT] Đang khởi tạo AI Local (EasyOCR & YOLO)... ---")
# Khởi tạo model
reader = easyocr.Reader(['en'], gpu=False) 
model_vehicle = YOLO('yolov8n.pt') 

VEHICLE_CLASSES = {1: "Bicycle", 2: "Car", 3: "Motorcycle", 5: "Bus", 7: "Truck"}
COLOR_RANGES = {
    "Red": (0, 0, 255), "Green": (0, 255, 0), "Blue": (255, 0, 0),
    "Yellow": (0, 255, 255), "White": (255, 255, 255), "Black": (0, 0, 0)
}

# Cấu hình API key Gemini Vision
GEMINI_API_KEY = os.getenv("GEMINI_API_KEY")
if GEMINI_API_KEY:
    genai.configure(api_key=GEMINI_API_KEY)
model_gemini = genai.GenerativeModel('gemini-2.5-flash') if GEMINI_API_KEY else None

# ================= 1. ISP PIPELINE (XỬ LÝ ẢNH CHUYÊN SÂU - MODIFIED) =================

def enhance_image_quality(img):
    """
    MODIFIED: Sử dụng Non-local Means Denoising cho ảnh bị nhiễu hạt nặng (High ISO noise).
    """
    if img is None or img.size == 0: return img

    # 1. Khử nhiễu mạnh (Slow but effective for grainy images)
    # h=10: Sức mạnh lọc nhiễu sáng. hColor=10: Sức mạnh lọc nhiễu màu.
    denoised = cv2.fastNlMeansDenoisingColored(img, None, 10, 10, 7, 21)

    # 2. Tăng độ sắc nét (Sharpening) để bù lại độ mờ sau khi khử nhiễu
    kernel = np.array([[0, -1, 0],
                       [-1, 5,-1],
                       [0, -1, 0]])
    sharpened = cv2.filter2D(denoised, -1, kernel)

    return sharpened

def preprocess_for_ocr(img_crop):
    """
    MODIFIED: Pipeline tối ưu cho chữ in đen trên giấy trắng trong điều kiện nhiễu.
    """
    if img_crop.size == 0: return img_crop
    
    # 1. Upscale cực đại (3x) để tách rõ các ký tự dính nhau
    h, w = img_crop.shape[:2]
    scale = 3.0
    img_crop = cv2.resize(img_crop, None, fx=scale, fy=scale, interpolation=cv2.INTER_CUBIC)

    # 2. Grayscale
    gray = cv2.cvtColor(img_crop, cv2.COLOR_BGR2GRAY)

    # 3. Gaussian Blur nhẹ để làm mịn bề mặt giấy trước khi Threshold
    gray_blurred = cv2.GaussianBlur(gray, (5, 5), 0)

    # 4. Otsu's Thresholding (Thay cho Adaptive)
    # Otsu tự động tìm ngưỡng tốt nhất để tách chữ đen ra khỏi nền giấy trắng
    # Rất hiệu quả khi ánh sáng trên tờ giấy tương đối đồng nhất.
    _, binary = cv2.threshold(gray_blurred, 0, 255, cv2.THRESH_BINARY + cv2.THRESH_OTSU)

    # 5. Morphological Open (Erosion -> Dilation)
    # Loại bỏ các chấm nhiễu nhỏ còn sót lại (noise removal)
    kernel = np.ones((2,2), np.uint8) # Kernel nhỏ để không làm mất nét chữ
    binary = cv2.morphologyEx(binary, cv2.MORPH_OPEN, kernel)

    return binary

# ================= 2. CORE LOGIC (MODIFIED RECOGNITION) =================

def upload_to_github(filepath, filename_only, timestamp_str):
    if not GITHUB_TOKEN:
        print("   [GH] Missing GITHUB_TOKEN, skip upload.")
        return "Upload_Disabled"

    url = f"https://api.github.com/repos/{GITHUB_REPO_OWNER}/{GITHUB_REPO_NAME}/contents/{GITHUB_BASE_PATH}/{filename_only}"
    try:
        with open(filepath, 'rb') as f:
            content = f.read()
        content_b64 = base64.b64encode(content).decode('utf-8')
        headers = {
            "Authorization": f"token {GITHUB_TOKEN}",
            "Content-Type": "application/json"
        }
        payload = {
            "message": f"Add vehicle violation image {timestamp_str}",
            "content": content_b64,
            "branch": GITHUB_BRANCH 
        }
        response = requests.put(url, headers=headers, json=payload)
        if response.status_code in [200, 201]:
            raw_url = f"https://raw.githubusercontent.com/{GITHUB_REPO_OWNER}/{GITHUB_REPO_NAME}/{GITHUB_BRANCH}/{GITHUB_BASE_PATH}/{filename_only}"
            print(f"   [GH] Upload thành công! URL: {raw_url}")
            return raw_url
        return "Upload_Failed"
    except Exception as e:
        print(f"   [GH ERROR] {e}")
        return "Upload_Failed"

def save_to_mysql(data):
    try:
        conn = mysql.connector.connect(**DB_CONFIG)
        cursor = conn.cursor()
        sql = """
            INSERT INTO vehicle_logs (date, speed, is_overspeed, color, type, license_plate, image_path)
            VALUES (%s, %s, %s, %s, %s, %s, %s)
        """
        val = (data['date'], data['speed'], data['is_overspeed'], data['color'], 
               data['type'], data['license_plate'], data['image_path'])
        cursor.execute(sql, val)
        conn.commit()
        print("   [DB] Đã lưu vào MySQL thành công!")
        cursor.close()
        conn.close()
        return True
    except Exception as e:
        print(f"   [DB ERROR] {e}")
        return False

def xac_dinh_mau(vehicle_img):
    if vehicle_img.size == 0: return "Unknown"
    h, w, _ = vehicle_img.shape
    center = vehicle_img[int(h*0.3):int(h*0.7), int(w*0.3):int(w*0.7)]
    avg = np.average(np.average(center if center.size > 0 else vehicle_img, axis=0), axis=0)
    min_dist = float('inf')
    found_color = "Unknown"
    for name, val in COLOR_RANGES.items():
        dist = np.linalg.norm(avg - np.array(val))
        if dist < min_dist:
            min_dist = dist
            found_color = name
    return found_color

def xu_ly_ocr_geminivision(img_path):
    if not model_gemini:
        print("[GEMINI] Missing GEMINI_API_KEY, skip Gemini OCR.")
        return "Unknown"

    try:
        with open(img_path, 'rb') as image_file:
            image_part = {
                "mime_type": "image/jpeg",
                "data": image_file.read()
            }
        
        # Yêu cầu tìm TẤT CẢ các biển số và trả về dạng danh sách cách nhau bởi dấu phẩy
        prompt = (
            "Hãy tìm tất cả các biển số xe có trong ảnh này. "
            "Trích xuất số và chữ cái của từng biển số. "
            "Nếu một biển số có 2 dòng, hãy viết liền chúng lại. "
            "Kết quả chỉ trả về danh sách các biển số, cách nhau bằng dấu phẩy (ví dụ: 30A-123.45, 51G-678.90). "
            "Không giải thích gì thêm."
        )

        response = model_gemini.generate_content([prompt, image_part])
        
        # Kiểm tra response có hợp lệ không
        if not response.candidates:
            print(f"[GEMINI ERROR] No candidates in response")
            return "Unknown"
        
        candidate = response.candidates[0]
        
        # Kiểm tra finish_reason
        if candidate.finish_reason != 1:  # 1 = STOP (normal)
            print(f"[GEMINI ERROR] Abnormal finish_reason: {candidate.finish_reason}")
            return "Unknown"
        
        # Kiểm tra có parts không
        if not candidate.content or not candidate.content.parts:
            print(f"[GEMINI ERROR] No valid parts in response")
            return "Unknown"
        
        # Truy cập text an toàn
        text = candidate.content.parts[0].text.strip() if candidate.content.parts[0].text else ""
        
        if not text:
            return "Unknown"

        # Xử lý làm sạch chuỗi: 
        # Tách theo dấu phẩy, loại bỏ khoảng trắng dư thừa, và lọc ký tự lạ cho từng biển số
        raw_plates = text.split(',')
        cleaned_plates = []
        
        for plate in raw_plates:
            # Chỉ giữ lại chữ cái in hoa, số, dấu chấm và dấu gạch ngang
            filtered = ''.join(c for c in plate.strip().upper() if c.isalnum() or c in ['.', '-'])
            if len(filtered) >= 4: # Một biển số thật thường dài hơn 4 ký tự
                cleaned_plates.append(filtered)
        
        if cleaned_plates:
            # Nối lại bằng dấu phẩy để lưu vào MySQL
            return ", ".join(cleaned_plates)
        
        return "Unknown"

    except Exception as e:
        print(f"[GEMINI ERROR] {e}")
        return "Unknown"

def phan_tich_va_doc_bien_so(img_original):
    # Bước 1: Khử nhiễu để Gemini nhìn rõ hơn
    img_clean = enhance_image_quality(img_original)
    
    # Bước 2: Lưu ảnh tạm để gửi cho Gemini
    temp_path = "temp_gemini_ocr_multi.jpg"
    cv2.imwrite(temp_path, img_clean)
    
    # Nhận chuỗi các biển số (ví dụ: "29A12345, 51G99999")
    all_plates = xu_ly_ocr_geminivision(temp_path)
    
    if os.path.exists(temp_path):
        os.remove(temp_path)
        
    best_vehicle = {
        "loai_xe": "Multiple/Detected", # Vì có nhiều xe, ta để nhãn chung
        "mau_sac": "N/A",                # Màu sắc khó xác định cho nhiều xe cùng lúc
        "bien_so": all_plates
    }
    
    print(f"[GEMINI OCR] Danh sách biển số: {all_plates}")
    return best_vehicle, img_clean

# ================= API ROUTING =================

@app.route('/upload', methods=['POST'])
def upload_image():
    try:
        print("\n" + "="*50)
        print("[+] NHẬN REQUEST MỚI")
        print("="*50)
        toc_do = float(request.form.get('speed', 0))
        print(f"Speed: {toc_do} km/h")
        
        timestamp = datetime.now()
        timestamp_str = timestamp.strftime("%Y%m%d_%H%M%S")
        filename_only = f"xe_{timestamp_str}.jpg"
        filepath = os.path.join(OUTPUT_FOLDER, filename_only)

        if 'imageFile' in request.files:
            request.files['imageFile'].save(filepath)
        elif request.data:
            with open(filepath, 'wb') as f: f.write(request.data)
        else:
            return jsonify({"status": "error", "msg": "No image"}), 400

        img = cv2.imread(filepath)
        # Bỏ flip nếu ảnh input đã đúng chiều (Dựa vào ảnh mẫu thấy chữ đúng chiều)
        # img = cv2.flip(img, 1) 

        # Chạy pipeline xử lý
        vehicle_info, img_processed = phan_tich_va_doc_bien_so(img)
        
        # Lưu lại ảnh kết quả
        cv2.imwrite(filepath, img_processed)

        # Upload
        image_public_url = upload_to_github(filepath, filename_only, timestamp_str)
        if os.path.exists(filepath): os.remove(filepath)

        is_overspeed = 1 if toc_do > SPEED_LIMIT else 0

        db_data = {
            "date": timestamp.strftime('%Y-%m-%d %H:%M:%S'),
            "speed": toc_do,
            "is_overspeed": is_overspeed,
            "color": vehicle_info['mau_sac'],
            "type": vehicle_info['loai_xe'],
            "license_plate": vehicle_info['bien_so'],
            "image_path": image_public_url
        }

        save_to_mysql(db_data)
        
        print(f"[RESULT] Biển số: {vehicle_info['bien_so']} | Xe: {vehicle_info['loai_xe']}")
        return jsonify({"status": "success", "data": db_data}), 200

    except Exception as e:
        print(f"Lỗi Critical: {e}")
        return jsonify({"status": "error", "msg": str(e)}), 500

# (Các API GET giữ nguyên)
@app.route('/api/vehicles', methods=['GET'])
def get_vehicles():
    try:
        conn = mysql.connector.connect(**DB_CONFIG)
        cursor = conn.cursor(dictionary=True)
        cursor.execute("SELECT * FROM vehicle_logs ORDER BY date DESC")
        data = cursor.fetchall()
        cursor.close()
        conn.close()
        return jsonify({"status": "success", "data": data}), 200
    except Exception as e:
        return jsonify({"status": "error", "msg": str(e)}), 500

@app.route('/api/stats', methods=['GET'])
def get_stats():
    try:
        conn = mysql.connector.connect(**DB_CONFIG)
        cursor = conn.cursor(dictionary=True)
        cursor.execute("SELECT COUNT(*) as total FROM vehicle_logs")
        total = cursor.fetchone()['total']
        cursor.execute("SELECT COUNT(*) as total FROM vehicle_logs WHERE is_overspeed=1")
        overspeed = cursor.fetchone()['total']
        cursor.close()
        conn.close()
        return jsonify({"status": "success", "data": {"total": total, "overspeed": overspeed}}), 200
    except Exception as e:
        return jsonify({"status": "error", "msg": str(e)}), 500

if __name__ == '__main__':
    # Chạy Port 449 chuẩn
    app.run(host='0.0.0.0', port=8000, debug=True)
