Local test instructions

1) Create a Python virtual environment (Windows PowerShell):

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

2) Start the test server:

```powershell
python server\server_test.py
```

The server will listen on `http://127.0.0.1:5000/upload` and save incoming files to `server/received_images`.

3) Prepare a test image at `test_esp32\\car.webp` (create folder and place an image).

4) Run the client test to POST the image and `speed` field:

```powershell
python tools\send_test.py
```

5) To test your ngrok tunnel instead of local server, edit `tools/send_test.py` and change `NGROK_URL` to your ngrok URL (https...).

Notes:
- The ESP32 code already sends multipart fields named `speed` and `imageFile`, which match this test server.
- If you get SSL or connection errors when using ngrok, make sure the ngrok tunnel is running and the URL is correct.
