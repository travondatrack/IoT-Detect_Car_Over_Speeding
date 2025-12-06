from flask import Flask, jsonify
from flask_cors import CORS
import mysql.connector
from mysql.connector import pooling
from datetime import timedelta

# ================= CẤU HÌNH HỆ THỐNG =================

DB_CONFIG = {
    'host': 'car-overspeeding-detection-project-anhmapbmt123.k.aivencloud.com',
    'port': 23612,
    'user': 'avnadmin',
    'password': 'AVNS_c_wy4wbAvAe5hGNC2OX',
    'database': 'traffic_system',
    'ssl_disabled': True,
    'charset': 'utf8mb4',
    'use_unicode': True,
    'autocommit': True
}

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

print("--- [INIT] Server khởi động ---")

# ================= API ENDPOINTS =================

@app.route('/api/vehicles', methods=['GET'])
def get_vehicles():
    """Lấy danh sách xe - chỉ fields cần thiết"""
    try:
        conn = connection_pool.get_connection()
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
        conn = connection_pool.get_connection()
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
        conn = connection_pool.get_connection()
        cursor = conn.cursor(dictionary=True)
        
        # SELECT với image_path để xem ảnh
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


if __name__ == '__main__':
    print("--- Server đang chạy trên http://0.0.0.0:5000 ---")
    app.run(host='0.0.0.0', port=5000, debug=True)