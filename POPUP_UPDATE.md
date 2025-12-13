# 🔔 Cập nhật Popup Cảnh báo Vi phạm Tốc độ

## 📝 Tổng quan

Đã cập nhật hệ thống popup cảnh báo cho xe vượt tốc độ mới được cập nhật từ database. Popup sẽ tự động hiển thị khi phát hiện xe mới vi phạm hoặc xe đang giám sát chuyển sang trạng thái vi phạm.

## ✨ Tính năng mới

### 1. **Popup Thông báo Tự động**

- ✅ Tự động hiển thị khi phát hiện xe mới vượt tốc độ
- ✅ Hiệu ứng trượt vào từ bên phải
- ✅ Animation nhấp nháy viền và nền để thu hút sự chú ý
- ✅ Icon cảnh báo với hiệu ứng rung
- ✅ Tự động đóng sau 10 giây

### 2. **Thông tin Chi tiết**

Popup hiển thị đầy đủ thông tin:

- 🚗 **Biển số xe**: Dễ dàng nhận diện
- 🏎️ **Tốc độ**: Hiển thị tốc độ vi phạm với màu đỏ nổi bật
- 🚙 **Loại xe**: Sedan, SUV, Truck, Bus, v.v.
- 🎨 **Màu sắc**: Màu của xe
- 🕐 **Thời gian**: Thời gian vi phạm được ghi nhận
- 📷 **Hình ảnh**: Hình ảnh vi phạm (nếu có)

### 3. **Tương tác Người dùng**

- 👁️ **Nút "Xem chi tiết"**: Mở modal chi tiết xe
- ❌ **Nút "Đóng"**: Đóng popup thủ công
- 🔊 **Âm thanh cảnh báo**: Phát âm thanh khi có vi phạm mới

### 4. **Tự động Làm mới Dữ liệu**

- 🔄 Auto-refresh mỗi 5 giây
- 📊 Tự động cập nhật danh sách xe, thống kê
- 🗺️ Cập nhật markers trên bản đồ
- 📈 Cập nhật biểu đồ

### 5. **Tối ưu hiệu suất**

- ⚡ Chỉ fetch vi phạm mới từ DB (sử dụng `last_id` parameter)
- 💾 Track violation ID để tránh duplicate
- 🎯 Không hiển thị popup khi lần đầu load trang

## 🎨 Giao diện

### Desktop

```
┌─────────────────────────────────────────┐
│ ⚠️ CẢNH BÁO VI PHẠM TỐC ĐỘ!           │ ← Đỏ, nhấp nháy
├─────────────────────────────────────────┤
│ 🚗 Biển số:        29A-12345           │
│ 🏎️ Tốc độ:        85 km/h  ← Đỏ nổi   │
│ 🚙 Loại xe:        Sedan               │
│ 🎨 Màu sắc:        Trắng               │
│ 🕐 Thời gian:      13/12/2025 14:30   │
│ ┌─────────────────────────────────────┐ │
│ │     [Hình ảnh vi phạm]             │ │
│ └─────────────────────────────────────┘ │
├─────────────────────────────────────────┤
│ [👁️ Xem chi tiết]  [❌ Đóng]          │
└─────────────────────────────────────────┘
```

### Mobile

- Responsive, tự động điều chỉnh theo màn hình
- Buttons xếp dọc trên mobile
- Font size tối ưu cho thiết bị nhỏ

## 🔧 Thay đổi Code

### Frontend (script.js)

#### 1. Thêm biến tracking:

```javascript
let lastSeenViolationId = 0;
let isFirstLoad = true;
```

#### 2. Cập nhật `fetchVehicles()`:

- Lưu trữ trạng thái xe trước đó
- So sánh để phát hiện vi phạm mới
- Gọi `checkForNewSpeedingViolations()`

#### 3. Hàm mới:

```javascript
// Kiểm tra vi phạm mới
checkForNewSpeedingViolations(previousCars, currentCars);

// Hiển thị popup
showSpeedingViolationPopup(car);

// Phát âm thanh
playNotificationSound();

// Xem chi tiết từ popup
viewCarDetail(carId);
```

#### 4. Auto-refresh:

```javascript
setInterval(async () => {
  await fetchVehicles();
  await updateStatsCards();
  renderCarTable();
  if (selectedCarId) {
    updateMapMarkers();
  }
}, 5000); // Mỗi 5 giây
```

#### 5. Tối ưu `fetchRecentViolations()`:

- Sử dụng `last_id` parameter
- Chỉ fetch vi phạm mới

### Backend (backend.py)

#### Cập nhật endpoint `/api/violations`:

```python
@app.route('/api/violations', methods=['GET'])
def get_violations():
    last_id = request.args.get('last_id', 0, type=int)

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
```

### CSS (style.css)

Thêm 200+ dòng CSS cho:

- `.violation-popup`: Container chính
- `.violation-popup-content`: Nội dung
- `.violation-popup-header`: Header với animation
- `.violation-popup-body`: Body với info rows
- `.violation-popup-footer`: Footer với buttons
- Animations: `slideIn`, `pulse-border`, `pulse-bg`, `shake`, `pulse-text`
- Dark mode support
- Responsive design

## 🎯 Cách hoạt động

### Flow chính:

1. **Khởi động**:

   - Load dữ liệu ban đầu
   - Set `isFirstLoad = true` để không hiện popup

2. **Auto-refresh (mỗi 5s)**:

   - Fetch dữ liệu xe mới từ DB
   - Lưu trạng thái cũ

3. **So sánh**:

   - So sánh xe cũ vs xe mới
   - Phát hiện:
     - Xe mới + vượt tốc độ
     - Xe cũ chuyển sang vượt tốc độ

4. **Hiển thị Popup**:

   - Tạo popup element
   - Animate vào màn hình
   - Phát âm thanh
   - Auto-remove sau 10s

5. **Tracking**:
   - Update `lastSeenViolationId`
   - Tránh hiện popup duplicate

## 🚀 Cách sử dụng

### Người dùng:

1. Mở dashboard
2. Popup tự động hiện khi có vi phạm mới
3. Có thể:
   - Click "Xem chi tiết" để xem thông tin đầy đủ
   - Click "Đóng" để đóng popup
   - Đợi 10s để tự động đóng

### Developer:

Để test popup:

```javascript
// Test manual trong console:
const testCar = {
  id: "VEH123",
  plate: "29A-12345",
  speed: 85,
  type: "Sedan",
  color: "Trắng",
  lastUpdate: Date.now(),
  imagePath: "path/to/image.jpg",
};

showSpeedingViolationPopup(testCar);
```

## 📱 Responsive

### Desktop (> 768px):

- Popup 450px width
- Fixed vị trí: top-right
- Full features

### Mobile (≤ 768px):

- Full width với margins
- Buttons xếp dọc
- Font sizes nhỏ hơn
- Optimized padding

## 🎨 Dark Mode

Popup hỗ trợ dark mode:

- Background tối
- Borders và shadows điều chỉnh
- Text colors tối ưu
- Contrast tốt

## ⚡ Performance

### Tối ưu:

1. ✅ Chỉ fetch vi phạm mới (not all)
2. ✅ Track last violation ID
3. ✅ Prevent duplicate notifications
4. ✅ Stagger multiple popups (500ms delay)
5. ✅ Auto-remove DOM elements
6. ✅ Efficient animations (CSS transform)

### Resource usage:

- 🔄 Auto-refresh: 5 giây
- 📊 Data transfer: Minimal (chỉ new violations)
- 💾 Memory: Auto-cleanup sau 10s
- 🎬 Animations: GPU-accelerated (transform, opacity)

## 🐛 Xử lý lỗi

### Âm thanh:

- Try/catch để tránh lỗi nếu audio không supported
- Silently fail nếu user chưa interact với page

### API:

- Error handling trong `fetchVehicles()`
- Fallback nếu API lỗi

### Multiple popups:

- Stagger by 500ms
- Max 3-4 popups cùng lúc visible

## 📝 Notes

### Cần lưu ý:

1. Popup chỉ hiện sau lần load đầu tiên
2. Cần user interaction trước khi phát âm thanh (browser policy)
3. Auto-refresh có thể tăng traffic - điều chỉnh interval nếu cần
4. Hình ảnh vi phạm phải có path hợp lệ

### Future improvements:

- [ ] Configurable refresh interval
- [ ] Sound on/off toggle
- [ ] Notification history
- [ ] Desktop notifications API
- [ ] WebSocket for real-time updates
- [ ] Custom sound selection
- [ ] Priority levels for violations

## 🎉 Kết quả

### Trước:

- ❌ Không có cảnh báo tự động
- ❌ Phải refresh thủ công
- ❌ Dễ bỏ lỡ vi phạm mới

### Sau:

- ✅ Popup tự động, rõ ràng
- ✅ Auto-refresh mỗi 5s
- ✅ Không bỏ lỡ bất kỳ vi phạm nào
- ✅ Âm thanh + hiệu ứng thu hút
- ✅ UX tốt hơn nhiều

---

**Ngày cập nhật**: 13/12/2025  
**Version**: 2.0  
**Tác giả**: Esys Development Team
