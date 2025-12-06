from flask import Flask, request, jsonify
from flask_cors import CORS
import mysql.connector
from datetime import datetime
from groq import Groq
import json

# Groq AI Configuration
GROQ_API_KEY = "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"
client = Groq(api_key=GROQ_API_KEY)

# Database config
DB_CONFIG = {
    'host': 'car-overspeeding-detection-project-anhmapbmt123.k.aivencloud.com',
    'port': 23612,
    'user': 'avnadmin',
    'password': 'AVNS_c_wy4wbAvAe5hGNC2OX',
    'database': 'traffic_system',
    'ssl_disabled': True
}

app = Flask(__name__)
CORS(app)

def get_db_connection():
    """Tạo kết nối database"""
    try:
        return mysql.connector.connect(**DB_CONFIG)
    except Exception as e:
        print(f"[DB ERROR] Không thể kết nối database: {e}")
        return None


def get_basic_stats():
    """Lấy thống kê cơ bản nhanh từ database"""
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
        print(f"[ERROR] get_basic_stats: {e}")
        if cursor:
            cursor.close()
        if conn:
            conn.close()
        return None


def process_chatbot_query(user_message):
    """Xử lý câu hỏi bằng Groq AI - với đầy đủ thông tin từ database"""
    
    try:
        # Lấy thống kê đầy đủ từ database
        stats = get_basic_stats()
        
        if not stats:
            return "⚠️ Không thể kết nối database. Vui lòng kiểm tra lại hệ thống."
        
        # Tạo context đầy đủ cho AI
        context = f"""Bạn là trợ lý AI của hệ thống giám sát giao thông.

THÔNG TIN DATABASE:
- Bảng: vehicle_logs
- Các trường: id (int, auto_increment), date (datetime), speed (float), is_overspeed (tinyint 0/1), color (varchar), type (varchar), license_plate (varchar), image_path (text)

THỐNG KÊ TỔNG QUAN:
- Tổng số xe: {stats['total_vehicles']} xe
- Xe vi phạm tốc độ: {stats['total_overspeed']} xe ({stats['violation_rate']}%)
- Xe tuân thủ: {stats['normal_vehicles']} xe
- Tốc độ trung bình: {stats['avg_speed']} km/h
- Tốc độ thấp nhất: {stats['min_speed']} km/h
- Tốc độ cao nhất: {stats['max_speed']} km/h
- Giới hạn tốc độ: 50 km/h

PHÂN TÍCH THEO MÀU XE:
{json.dumps(stats['by_color'], ensure_ascii=False)}

PHÂN TÍCH THEO LOẠI XE:
{json.dumps(stats['by_type'], ensure_ascii=False)}

VI PHẠM GẦN ĐÂY (10 xe):
{json.dumps(stats['recent_violations'], ensure_ascii=False)}

TOP 5 XE NHANH NHẤT:
{json.dumps(stats['top_fastest'], ensure_ascii=False)}

CÂU HỎI CỦA NGƯỜI DÙNG:
{user_message}

HƯỚNG DẪN:
- Trả lời bằng tiếng Việt, ngắn gọn (2-4 câu)
- Nếu hỏi về giao thông, dùng số liệu trên (chính xác)
- Nếu hỏi chủ đề khác, trả lời bằng kiến thức chung
- Dùng **bold** cho số liệu quan trọng
- Nếu hỏi về xe cụ thể (biển số/màu/loại), tìm trong dữ liệu trên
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
        )
        return chat_completion.choices[0].message.content
        
    except Exception as e:
        print(f"[CHATBOT ERROR] {e}")
        return "Xin lỗi, đã có lỗi xảy ra khi xử lý câu hỏi của bạn. Vui lòng thử lại."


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


if __name__ == '__main__':
    print("--- Chatbot server đang chạy trên http://0.0.0.0:5001 ---")
    print("--- Endpoint: POST http://localhost:5001/api/chatbot ---")
    app.run(host='0.0.0.0', port=5001, debug=True)
