import requests

NGROK_URL = "https://unexpeditious-vasoinhibitory-tameika.ngrok-free.dev/upload"
IMAGE_PATH = r"test_esp32\motorbike.webp"

# Giả lập dữ liệu gửi đi (Multipart/form-data)
payload = {
    'speed': '65' # Giả sử xe chạy 65km/h (Sẽ bị tính là quá tốc độ)
}
files = {
    'imageFile': open(IMAGE_PATH, 'rb')
}

print(f"Đang gửi ảnh và tốc độ 65km/h đến: {NGROK_URL}")
response = requests.post(NGROK_URL, files=files, data=payload)

print(response.text)



