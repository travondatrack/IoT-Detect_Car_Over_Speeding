from flask import Flask, request, jsonify, send_from_directory, abort
from pathlib import Path
import os
import time

app = Flask(__name__)

UPLOAD_DIR = Path("server") / "received_images"
UPLOAD_DIR.mkdir(exist_ok=True)

@app.route('/upload', methods=['POST'])
def upload():
    speed = request.form.get('speed')
    img = request.files.get('imageFile')
    saved = False
    filename = None
    if img:
        orig_name = img.filename or 'upload.jpg'
        # create unique filename with timestamp to avoid collisions and identify ESP uploads
        filename = f"{int(time.time())}_{orig_name}"
        save_path = UPLOAD_DIR / filename
        img.save(save_path)
        saved = True
    app.logger.info('Received upload: speed=%s saved=%s path=%s', speed, saved, filename)
    if saved:
        return jsonify({'ok': True, 'speed': speed, 'filename': filename}), 200
    else:
        return jsonify({'ok': False, 'speed': speed, 'filename': filename, 'error': 'no file provided'}), 400


# Simple index page to list uploaded files
@app.route('/', methods=['GET'])
def index():
    files = []
    for p in sorted(UPLOAD_DIR.iterdir(), key=lambda x: x.stat().st_mtime, reverse=True):
        if p.is_file():
            files.append(p.name)
    html = ['<html><head><meta charset="utf-8"><title>Uploads</title></head><body>']
    html.append('<h1>Uploaded files</h1>')
    html.append('<ul>')
    for f in files:
        html.append(f'<li><a href="/files/{f}">{f}</a></li>')
    html.append('</ul>')
    html.append('</body></html>')
    return '\n'.join(html)


@app.route('/files/<path:filename>', methods=['GET'])
def serve_file(filename):
    candidate = UPLOAD_DIR / filename
    if not candidate.exists() or not candidate.is_file():
        abort(404)
    return send_from_directory(UPLOAD_DIR, filename)

if __name__ == '__main__':
    app.run(host='0.0.0.0', port=5000, debug=True)
