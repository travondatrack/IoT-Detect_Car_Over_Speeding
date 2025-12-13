from flask import Flask, request, jsonify
from flask_cors import CORS
import mysql.connector
from mysql.connector import pooling
from datetime import datetime
from groq import Groq
import json
import os
from dotenv import load_dotenv

# Load environment variables
load_dotenv()

# ================= CẤU HÌNH HỆ THỐNG =================

# Database config
DB_CONFIG = {
    'host': os.getenv('DB_HOST', 'car-overspeeding-detection-project-anhmapbmt123.k.aivencloud.com'),
    'port': int(os.getenv('DB_PORT', 23612)),
    'user': os.getenv('DB_USER', 'avnadmin'),
    'password': os.getenv('DB_PASSWORD', 'AVNS_c_wy4wbAvAe5hGNC2OX'),
    'database': os.getenv('DB_NAME', 'traffic_system'),
    'ssl_disabled': True,
    'charset': 'utf8mb4',
    'use_unicode': True,
    'autocommit': True
}

# Groq AI Configuration
GROQ_API_KEY = os.getenv('GROQ_API_KEY', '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')
client = Groq(api_key=GROQ_API_KEY)

# ================= KHỞI TẠO FLASK APP =================

app = Flask(__name__)
CORS(app)

# Tạo connection pool
try:
    connection_pool = pooling.MySQLConnectionPool(
        pool_name="api_pool",
        pool_size=5,
        pool_reset_session=True,
        **DB_CONFIG
    )
    print("--- [INIT] Connection pool created ---")
    
    # Test connection
    test_conn = connection_pool.get_connection()
    test_cursor = test_conn.cursor()
    test_cursor.execute("SELECT 1")
    test_cursor.fetchone()
    test_cursor.close()
    test_conn.close()
    print("--- [INIT] Database connection OK ---")
except Exception as e:
    print(f"[ERROR] Cannot create pool: {e}")
    connection_pool = None

print("--- [INIT] Unified Backend Server khởi động ---")

# ================= HELPER FUNCTIONS =================

def get_db_connection():
    """Tạo kết nối database từ pool"""
    try:
        return connection_pool.get_connection()
    except Exception as e:
        print(f"[DB ERROR] Không thể kết nối database: {e}")
        return None


def get_chatbot_stats():
    """Lấy thống kê cho chatbot"""
    conn = None
    cursor = None
    
    try:
        conn = get_db_connection()
        if not conn:
            return None
        
        cursor = conn.cursor(dictionary=True)
        
        # 1. Thống kê cơ bản
        cursor.execute("SELECT COUNT(*) as total FROM vehicle_logs")
        total_vehicles = cursor.fetchone()['total']
        
        cursor.execute("SELECT COUNT(*) as total FROM vehicle_logs WHERE is_overspeed = 1")
        total_overspeed = cursor.fetchone()['total']
        
        cursor.execute("SELECT AVG(speed) as avg_speed, MIN(speed) as min_speed, MAX(speed) as max_speed FROM vehicle_logs")
        speed_stats = cursor.fetchone()
        avg_speed = float(speed_stats['avg_speed']) if speed_stats['avg_speed'] else 0
        min_speed = float(speed_stats['min_speed']) if speed_stats['min_speed'] else 0
        max_speed = float(speed_stats['max_speed']) if speed_stats['max_speed'] else 0
        
        # 2. Thống kê theo màu
        cursor.execute("""
            SELECT color, COUNT(*) as count, SUM(is_overspeed) as overspeed_count
            FROM vehicle_logs 
            GROUP BY color
            ORDER BY count DESC
        """)
        color_stats = cursor.fetchall()
        colors = [{"color": item['color'], "count": int(item['count']), "overspeed": int(item['overspeed_count'] or 0)} for item in color_stats]
        
        # 3. Thống kê theo loại xe
        cursor.execute("""
            SELECT type, COUNT(*) as count, SUM(is_overspeed) as overspeed_count
            FROM vehicle_logs 
            GROUP BY type
            ORDER BY count DESC
        """)
        type_stats = cursor.fetchall()
        types = [{"type": item['type'], "count": int(item['count']), "overspeed": int(item['overspeed_count'] or 0)} for item in type_stats]
        
        # 4. Xe vi phạm gần đây (10 xe)
        cursor.execute("""
            SELECT license_plate, speed, type, color, date
            FROM vehicle_logs 
            WHERE is_overspeed = 1
            ORDER BY date DESC 
            LIMIT 10
        """)
        violations = cursor.fetchall()
        recent_violations = []
        for v in violations:
            recent_violations.append({
                "plate": v['license_plate'],
                "speed": float(v['speed']),
                "type": v['type'],
                "color": v['color'],
                "date": v['date'].strftime('%Y-%m-%d %H:%M:%S') if v['date'] else None
            })
        
        # 5. Xe nhanh nhất (5 xe)
        cursor.execute("""
            SELECT license_plate, speed, type, color, date
            FROM vehicle_logs 
            ORDER BY speed DESC 
            LIMIT 5
        """)
        fastest = cursor.fetchall()
        top_fastest = []
        for f in fastest:
            top_fastest.append({
                "plate": f['license_plate'],
                "speed": float(f['speed']),
                "type": f['type'],
                "color": f['color'],
                "date": f['date'].strftime('%Y-%m-%d %H:%M:%S') if f['date'] else None
            })
        
        cursor.close()
        conn.close()
        
        return {
            "total_vehicles": total_vehicles,
            "total_overspeed": total_overspeed,
            "normal_vehicles": total_vehicles - total_overspeed,
            "violation_rate": round((total_overspeed / total_vehicles * 100), 2) if total_vehicles > 0 else 0,
            "avg_speed": round(avg_speed, 1),
            "min_speed": round(min_speed, 1),
            "max_speed": round(max_speed, 1),
            "by_color": colors,
            "by_type": types,
            "recent_violations": recent_violations,
            "top_fastest": top_fastest
        }
        
    except Exception as e:
        print(f"[ERROR] get_chatbot_stats: {e}")
        if cursor:
            cursor.close()
        if conn:
            conn.close()
        return None


def is_traffic_related_query(user_message):
    """Phân loại câu hỏi có liên quan đến giao thông/IoT hay không"""
    
    # Từ khóa liên quan giao thông/IoT
    traffic_keywords = [
        'xe', 'ô tô', 'car', 'vehicle', 'biển số', 'license', 'plate',
        'tốc độ', 'speed', 'km/h', 'kmh', 'nhanh', 'chạy',
        'vi phạm', 'violation', 'overspeed', 'quá tốc độ',
        'giao thông', 'traffic', 'đường', 'road',
        'màu', 'color', 'đỏ', 'xanh', 'trắng', 'đen', 'vàng',
        'loại', 'type', 'sedan', 'suv', 'truck', 'bus',
        'thống kê', 'stats', 'statistics', 'số liệu', 'data',
        'bao nhiêu', 'how many', 'tổng', 'total', 'count',
        'trung bình', 'average', 'cao nhất', 'thấp nhất', 'max', 'min',
        'hôm nay', 'today', 'gần đây', 'recent',
        'giám sát', 'monitor', 'camera', 'sensor', 'iot',
        'dashboard', 'hệ thống', 'system'
    ]
    
    message_lower = user_message.lower()
    
    # Kiểm tra xem có từ khóa nào xuất hiện không
    for keyword in traffic_keywords:
        if keyword in message_lower:
            return True
    
    return False


def process_chatbot_query(user_message):
    """Xử lý câu hỏi bằng Groq AI - phân biệt câu hỏi IoT vs câu hỏi thường"""
    
    try:
        # Kiểm tra câu hỏi có liên quan giao thông/IoT không
        is_traffic = is_traffic_related_query(user_message)
        
        if is_traffic:
            # Câu hỏi về giao thông/IoT - lấy dữ liệu thống kê
            print(f"[CHATBOT] Phân loại: Câu hỏi về giao thông/IoT")
            
            stats = get_chatbot_stats()
            
            if not stats:
                return "⚠️ Không thể kết nối database. Vui lòng kiểm tra lại hệ thống."
            
            # Context cho câu hỏi IoT/Giao thông
            context = f"""Bạn là trợ lý AI của hệ thống giám sát giao thông IoT Car Dashboard.

🚗 THÔNG TIN HỆ THỐNG:
Đây là hệ thống giám sát xe thông minh, sử dụng camera và cảm biến để theo dõi tốc độ xe, phát hiện vi phạm.

📊 THỐNG KÊ THỜI GIAN THỰC:
- Tổng số xe đã qua: {stats['total_vehicles']} xe
- Xe vi phạm tốc độ: {stats['total_overspeed']} xe ({stats['violation_rate']}%)
- Xe tuân thủ: {stats['normal_vehicles']} xe
- Giới hạn tốc độ: 50 km/h
- Tốc độ trung bình: {stats['avg_speed']} km/h
- Tốc độ thấp nhất: {stats['min_speed']} km/h
- Tốc độ cao nhất: {stats['max_speed']} km/h

📈 PHÂN TÍCH THEO MÀU XE:
{json.dumps(stats['by_color'], ensure_ascii=False, indent=2)}

🚙 PHÂN TÍCH THEO LOẠI XE:
{json.dumps(stats['by_type'], ensure_ascii=False, indent=2)}

⚠️ VI PHẠM GẦN ĐÂY (10 xe mới nhất):
{json.dumps(stats['recent_violations'], ensure_ascii=False, indent=2)}

🏁 TOP 5 XE NHANH NHẤT:
{json.dumps(stats['top_fastest'], ensure_ascii=False, indent=2)}

❓ CÂU HỎI:
{user_message}

📝 HƯỚNG DẪN TRẢ LỜI:
1. Trả lời bằng tiếng Việt, ngắn gọn (2-5 câu)
2. SỬ DỤNG CHÍNH XÁC số liệu từ thống kê trên
3. Dùng **bold** hoặc emoji cho số liệu quan trọng
4. Nếu hỏi về xe cụ thể (biển số, màu, loại), tra cứu trong dữ liệu trên
5. Nếu không có dữ liệu, thông báo rõ ràng
6. Tập trung vào phân tích dữ liệu, không cần giải thích hệ thống trừ khi được hỏi
"""
        
        else:
            # Câu hỏi thường - không liên quan IoT
            print(f"[CHATBOT] Phân loại: Câu hỏi thường (không liên quan IoT)")
            
            # Context cho câu hỏi thường
            context = f"""Bạn là trợ lý AI thông minh, có khả năng trả lời các câu hỏi chung.

Lưu ý: Người dùng đang sử dụng hệ thống giám sát giao thông IoT, nhưng câu hỏi này KHÔNG liên quan đến giao thông hay dữ liệu xe.

CÂU HỎI:
{user_message}

HƯỚNG DẪN:
- Trả lời bằng tiếng Việt
- Ngắn gọn, dễ hiểu (2-5 câu)
- Không đề cập đến dữ liệu giao thông/xe nếu không được hỏi
- Trả lời chính xác dựa trên kiến thức chung
- Nếu không biết, hãy thành thật thừa nhận
"""
        
        # Gọi Groq AI
        chat_completion = client.chat.completions.create(
            messages=[
                {
                    "role": "user",
                    "content": context,
                }
            ],
            model="llama-3.3-70b-versatile",
            temperature=0.7,
        )
        
        response = chat_completion.choices[0].message.content
        
        # Thêm badge phân loại vào response
        if is_traffic:
            return f"🚗 **[Hệ thống IoT]**\n\n{response}"
        else:
            return f"💬 **[Trợ lý chung]**\n\n{response}"
        
    except Exception as e:
        print(f"[CHATBOT ERROR] {e}")
        return "Xin lỗi, đã có lỗi xảy ra khi xử lý câu hỏi của bạn. Vui lòng thử lại."


# ================= API ENDPOINTS - VEHICLES =================

@app.route('/api/vehicles', methods=['GET'])
def get_vehicles():
    """Lấy danh sách xe - chỉ fields cần thiết"""
    try:
        conn = get_db_connection()
        cursor = conn.cursor(dictionary=True)
        
        # Chỉ SELECT fields frontend dùng, LIMIT 100
        cursor.execute("""
            SELECT id, date, speed, is_overspeed, color, type, license_plate, image_path
            FROM vehicle_logs
            ORDER BY date DESC
            LIMIT 100
        """)
        
        vehicles = cursor.fetchall()
        
        # Convert datetime to string (DB đã lưu giờ Việt Nam)
        for v in vehicles:
            if v['date']:
                v['date'] = v['date'].strftime('%Y-%m-%dT%H:%M:%S')
        
        cursor.close()
        conn.close()
        
        return jsonify({"status": "success", "data": vehicles}), 200
        
    except Exception as e:
        print(f"[API ERROR] /api/vehicles: {e}")
        return jsonify({"status": "error", "msg": str(e)}), 500


@app.route('/api/stats', methods=['GET'])
def get_stats():
    """Lấy thống kê tổng quan - 1 query tối ưu"""
    try:
        conn = get_db_connection()
        cursor = conn.cursor(dictionary=True)
        
        # Gộp tất cả thành 1 query
        cursor.execute("""
            SELECT 
                COUNT(*) as total,
                SUM(CASE WHEN is_overspeed = 1 THEN 1 ELSE 0 END) as overspeed_count,
                AVG(speed) as avg_speed,
                MAX(date) as last_update
            FROM vehicle_logs
        """)
        
        result = cursor.fetchone()
        cursor.close()
        conn.close()
        
        stats = {
            "totalCars": result['total'],
            "overspeedCars": result['overspeed_count'],
            "avgSpeed": round(float(result['avg_speed'] or 0), 1),
            "lastUpdate": result['last_update'].strftime('%Y-%m-%dT%H:%M:%S') if result['last_update'] else None
        }
        
        return jsonify({"status": "success", "data": stats}), 200
        
    except Exception as e:
        print(f"[API ERROR] /api/stats: {e}")
        return jsonify({"status": "error", "msg": str(e)}), 500


@app.route('/api/violations', methods=['GET'])
def get_violations():
    """Lấy danh sách vi phạm gần đây - chỉ fields cần thiết"""
    try:
        conn = get_db_connection()
        cursor = conn.cursor(dictionary=True)
        
        # Lấy last_id từ query params để chỉ lấy vi phạm mới
        last_id = request.args.get('last_id', 0, type=int)
        
        # SELECT với image_path để xem ảnh
        if last_id > 0:
            # Chỉ lấy vi phạm mới hơn last_id
            cursor.execute("""
                SELECT id, date, speed, license_plate, color, type, image_path
                FROM vehicle_logs
                WHERE is_overspeed = 1 AND id > %s
                ORDER BY date DESC
                LIMIT 20
            """, (last_id,))
        else:
            # Lấy 10 vi phạm gần nhất
            cursor.execute("""
                SELECT id, date, speed, license_plate, color, type, image_path
                FROM vehicle_logs
                WHERE is_overspeed = 1
                ORDER BY date DESC
                LIMIT 10
            """)
        
        violations = cursor.fetchall()
        
        # Convert datetime to string (DB đã lưu giờ Việt Nam)
        for v in violations:
            if v['date']:
                v['date'] = v['date'].strftime('%Y-%m-%dT%H:%M:%S')
        
        cursor.close()
        conn.close()
        
        return jsonify({"status": "success", "data": violations}), 200
        
    except Exception as e:
        print(f"[API ERROR] /api/violations: {e}")
        return jsonify({"status": "error", "msg": str(e)}), 500


# ================= API ENDPOINTS - CHATBOT =================

@app.route('/api/chatbot', methods=['POST'])
def chatbot():
    """API endpoint cho chatbot"""
    try:
        data = request.get_json()
        user_message = data.get('message', '')
        
        print(f"[CHATBOT] Nhận câu hỏi: {user_message}")
        
        if not user_message:
            return jsonify({
                "status": "error",
                "message": "Vui lòng nhập câu hỏi."
            }), 400
        
        response = process_chatbot_query(user_message)
        print(f"[CHATBOT] Trả lời: {response[:100]}...")
        
        return jsonify({
            "status": "success",
            "response": response,
            "timestamp": datetime.now().isoformat()
        }), 200
        
    except Exception as e:
        print(f"[API ERROR] {str(e)}")
        return jsonify({
            "status": "error",
            "message": str(e)
        }), 500


# ================= ROOT ENDPOINT =================

@app.route('/', methods=['GET'])
def index():
    """API info endpoint"""
    return jsonify({
        "name": "IoT Car Dashboard - Unified Backend API",
        "version": "1.0.0",
        "endpoints": {
            "vehicles": "GET /api/vehicles",
            "stats": "GET /api/stats",
            "violations": "GET /api/violations",
            "chatbot": "POST /api/chatbot"
        },
        "status": "running"
    }), 200


# ================= RUN SERVER =================

if __name__ == '__main__':
    port = int(os.getenv('PORT', 5000))
    print("=" * 60)
    print("   IoT Car Dashboard - Unified Backend Server")
    print("=" * 60)
    print("   API Server + Chatbot combined")
    print(f"   Running on: http://0.0.0.0:{port}")
    print("=" * 60)
    print("\nAvailable Endpoints:")
    print("  GET  /api/vehicles   - Danh sách xe")
    print("  GET  /api/stats      - Thống kê tổng quan")
    print("  GET  /api/violations - Vi phạm gần đây")
    print("  POST /api/chatbot    - Chatbot AI")
    print("=" * 60)
    app.run(host='0.0.0.0', port=port, debug=False)

