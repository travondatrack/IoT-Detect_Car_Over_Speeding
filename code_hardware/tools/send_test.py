import requests
from pathlib import Path

NGROK_URL = "http://127.0.0.1:5000/upload"  # change to your ngrok URL when ready
IMAGE_PATH = Path(r"test_esp32\car.webp")
SPEED = 65.0

if not IMAGE_PATH.exists():
    print(f"File not found: {IMAGE_PATH}. Creating a tiny placeholder image for testing.")
    IMAGE_PATH.parent.mkdir(parents=True, exist_ok=True)
    # Create a minimal 1x1 PNG image (works for testing multipart upload)
    png_bytes = b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x00\x00\x01\x00\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89\x00\x00\x00\nIDATx\x9cc`\x00\x00\x00\x02\x00\x01\xe2!\xbc3\x00\x00\x00\x00IEND\xaeB`\x82"
    with IMAGE_PATH.open('wb') as f:
        f.write(png_bytes)
    print(f"Created placeholder: {IMAGE_PATH}")

print(f"Sending image {IMAGE_PATH} and speed {SPEED} to: {NGROK_URL}")
with IMAGE_PATH.open('rb') as f:
    files = { 'imageFile': (IMAGE_PATH.name, f, 'image/webp') }
    data = { 'speed': f"{SPEED:.1f}" }
    try:
        r = requests.post(NGROK_URL, files=files, data=data, timeout=30)
    except requests.exceptions.RequestException as e:
        print('Request failed:', e)
    else:
        print('HTTP status:', r.status_code)
        print('Response:', r.text)
        if r.status_code == 200:
            print('Upload appear OK')
        else:
            print('Upload failed or server returned error')
