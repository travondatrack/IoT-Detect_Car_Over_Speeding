# IoT Car Overspeed Detection System

## Overview
IoT Car Overspeed Detection System is a web-based traffic monitoring project that detects overspeeding vehicles, stores violation records, and visualizes traffic data through a dashboard. The system combines an ESP32-CAM hardware capture flow, a Flask REST API, a MySQL database, and AI-assisted vehicle data analysis.

## Features
- Real-time dashboard for total vehicles, overspeed violations, average speed, and system status.
- Vehicle violation list with search, filtering, detail modal, image preview, and export options.
- Overspeed notification popup for newly detected violation records.
- Analytics charts for traffic and violation trends.
- Interactive map view using Leaflet and OpenStreetMap.
- AI chatbot endpoint for asking questions about traffic data.
- ESP32-CAM upload bridge for sending captured images to the backend pipeline.

## Demo
Demo video:

[Watch demo.mp4](demo.mp4)

Project report:

[Open 18-ESYS-ST2.docx](18-ESYS-ST2.docx)

Dashboard preview:

![Dashboard screenshot](Screenshots.jpg)

## Tech Stack
- Frontend: HTML5, CSS3, JavaScript, Chart.js, Leaflet, jsPDF
- Backend: Python, Flask, Flask-CORS, Gunicorn
- Database: MySQL
- AI/ML: Groq API for chatbot support, YOLOv8/EasyOCR-oriented image processing flow
- Hardware: ESP32-CAM, ESP-IDF
- Cloud: Render-ready service configuration, optional hosted MySQL provider

## Installation
Clone the repository:

```bash
git clone https://github.com/your-username/iot-car-overspeed-detection.git
cd iot-car-overspeed-detection
```

Install backend dependencies:

```bash
cd Backend
pip install -r requirements.txt
```

Create the backend environment file:

```bash
copy .env.example .env
```

Return to the project root and create the frontend local config:

```bash
copy config.example.js config.js
```

For hardware helper tools:

```bash
cd code_hardware
pip install -r requirements.txt
copy .env.example .env
```

## Usage
Start the Flask backend:

```bash
cd Backend
python backend.py
```

Open `index.html` in a browser, or serve the project root with any static file server. The dashboard reads API settings from `config.js`.

For ESP32-CAM development, configure Wi-Fi and upload server values through ESP-IDF menuconfig, then build and flash the firmware from `code_hardware`.

## Project Structure
```text
.
|-- Backend/
|   |-- backend.py
|   |-- requirements.txt
|   `-- .env.example
|-- code_hardware/
|   |-- main/
|   |-- server/
|   |-- tools/
|   |-- requirements.txt
|   `-- .env.example
|-- index.html
|-- script.js
|-- style.css
|-- config.example.js
|-- render.yaml
|-- demo.mp4
|-- 18-ESYS-ST2.docx
`-- Screenshots.jpg
```

## API
Base URL is configured in `config.js`.

| Method | Endpoint | Description |
| --- | --- | --- |
| GET | `/api/vehicles` | Returns vehicle records for the dashboard. |
| GET | `/api/stats` | Returns summary statistics. |
| GET | `/api/violations?last_id=0` | Returns overspeed violation records after a given ID. |
| POST | `/api/chatbot` | Sends a user message to the chatbot service. |
| GET | `/` | Returns backend service status. |

Hardware/local upload endpoints:

| Method | Endpoint | Description |
| --- | --- | --- |
| POST | `/local_upload` | Local bridge endpoint used by ESP32-CAM uploads. |
| POST | `/upload` | Test upload endpoint used by hardware test scripts. |

## Configuration
Frontend configuration is loaded from `config.js`, which should be created from `config.example.js`.

Backend configuration is loaded from `Backend/.env`, which should be created from `Backend/.env.example`.

Hardware helper configuration is loaded from `code_hardware/.env`, which should be created from `code_hardware/.env.example`.

ESP32 firmware configuration uses ESP-IDF Kconfig options:

- `ESP_WIFI_SSID`
- `ESP_WIFI_PASSWORD`
- `UPLOAD_SERVER_URL`

## Environment Variables
Backend:

| Variable | Description |
| --- | --- |
| `DB_HOST` | MySQL host. |
| `DB_PORT` | MySQL port. |
| `DB_USER` | MySQL username. |
| `DB_PASSWORD` | MySQL password. |
| `DB_NAME` | MySQL database name. |
| `GROQ_API_KEY` | API key for chatbot support. |
| `PORT` | Backend server port. |

Hardware/test tools:

| Variable | Description |
| --- | --- |
| `GITHUB_TOKEN` | Optional token for uploading violation images to GitHub. |
| `GITHUB_REPO_OWNER` | GitHub repository owner for test upload flow. |
| `GITHUB_REPO_NAME` | GitHub repository name for test upload flow. |
| `GEMINI_API_KEY` | Optional key for Gemini-based OCR test flow. |
| `NGROK_URL` | Public upload URL for tunnel testing. |
| `ESP_HOST` | ESP device host used by uploader tools. |

Do not commit real `.env`, `config.js`, API keys, database credentials, Wi-Fi credentials, model weights, captured images, or generated build output.

## Screenshots
Main dashboard screenshot:

![Dashboard screenshot](Screenshots.jpg)

## Roadmap
- Add authentication and role-based access control.
- Add automated database migrations.
- Add unit and integration tests for API endpoints.
- Improve deployment documentation for Render and hardware setup.
- Add optional cloud object storage for violation images.
- Add CI checks for secret scanning and Python syntax validation.

## Contributing
Contributions are welcome. Please open an issue first for major changes, then submit a pull request with a clear description of the update.

Before submitting:

- Keep credentials out of the repository.
- Run the backend locally.
- Verify Python files compile.
- Update documentation when behavior or setup changes.

## License
This project is provided for educational and research purposes. Add or update the repository license file before publishing if you need a specific open-source license.

## Author
ESYS Team

## Acknowledgements
- Ultralytics YOLOv8
- EasyOCR
- Groq
- Flask
- Chart.js
- Leaflet
- OpenStreetMap
- Espressif ESP-IDF
