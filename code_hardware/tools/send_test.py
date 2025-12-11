# upload_test.py
import requests
import sys

NGROK_URL = "https://unexpeditious-vasoinhibitory-tameika.ngrok-free.dev/upload"
IMAGE_PATH = r"test_esp32\\car.webp"  # adjust path if needed
SPEED = "65"

def main():
    try:
        with open(IMAGE_PATH, 'rb') as f:
            files = {'imageFile': ('car.webp', f, 'image/jpeg')}
            data = {'speed': SPEED}
            print(f"Sending {IMAGE_PATH} and speed={SPEED} to {NGROK_URL}")
            resp = requests.post(NGROK_URL, files=files, data=data, timeout=30)
            print("Status:", resp.status_code)
            print("Response:", resp.text)
    except Exception as e:
        print("Error:", e)
        sys.exit(1)

if __name__ == '__main__':
    main()