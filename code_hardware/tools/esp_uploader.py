#!/usr/bin/env python3
"""
Poll an ESP device for saved captures, download them and upload to NGROK_URL.
Usage: set ESP_HOST and NGROK_URL below, then run.
"""
import requests
import sys
import os
from urllib.parse import urljoin

ESP_HOST = os.getenv('ESP_HOST', 'http://localhost')  # set to your ESP IP, include http://
NGROK_URL = os.getenv('NGROK_URL', 'http://localhost:8000/upload')

TIMEOUT = 10


def list_captures():
    try:
        r = requests.get(urljoin(ESP_HOST, '/captures'), timeout=TIMEOUT)
        if r.status_code != 200:
            print('Failed to list captures, status', r.status_code)
            return []
        names = [ln.strip() for ln in r.text.splitlines() if ln.strip()]
        return names
    except Exception as e:
        print('Error listing captures:', e)
        return []


def download_capture(name):
    try:
        r = requests.get(urljoin(ESP_HOST, '/capture'), params={'name': name}, timeout=TIMEOUT, stream=True)
        if r.status_code != 200:
            print('Failed to download', name, 'status', r.status_code)
            return None
        path = name
        with open(path, 'wb') as f:
            for chunk in r.iter_content(1024):
                if chunk:
                    f.write(chunk)
        return path
    except Exception as e:
        print('Error downloading', name, e)
        return None


def delete_capture(name):
    try:
        r = requests.delete(urljoin(ESP_HOST, '/capture'), params={'name': name}, timeout=TIMEOUT)
        return r.status_code == 200
    except Exception as e:
        print('Error deleting capture', name, e)
        return False


def upload_to_ngrok(image_path, speed='0'):
    try:
        with open(image_path, 'rb') as f:
            files = {'imageFile': (image_path, f, 'image/jpeg')}
            data = {'speed': speed}
            r = requests.post(NGROK_URL, files=files, data=data, timeout=30)
            return r.status_code, r.text
    except Exception as e:
        return None, str(e)


def main():
    names = list_captures()
    if not names:
        print('No captures found')
        return
    print('Found captures:', names)
    for n in names:
        print('Processing', n)
        path = download_capture(n)
        if not path:
            print('Skipping', n)
            continue
        # For now we don't have stored speed metadata; if you want speed saved, change ESP code to write <name>.meta
        speed = '0'
        status, text = upload_to_ngrok(path, speed)
        print('Upload result for', n, status, text)
        if status == 200:
            if delete_capture(n):
                print('Deleted', n, 'from ESP')
            else:
                print('Failed to delete', n)
        else:
            print('Not deleting', n, 'because upload failed')


if __name__ == '__main__':
    main()
