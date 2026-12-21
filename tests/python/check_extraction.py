"""Run the four extraction paths against a disposable database."""
from contextlib import closing
from pathlib import Path
import io
import json
import os
import sqlite3
import subprocess
import tempfile
import time

import numpy as np
import requests
from PIL import Image
from rasterio.io import MemoryFile
from rasterio.transform import from_origin

ROOT = Path(__file__).resolve().parents[2]
API = "http://127.0.0.1:18080/api/"


def task(operation, **params):
    response = requests.post(API+"native/"+operation, json=params, timeout=30)
    response.raise_for_status()
    return response.json()["id"]


def check(db):
    image = Image.open(ROOT/"python/views/assets/ames.png").convert("RGB")
    pixels = np.asarray(image.crop((0, 0, 531, 471)))
    with MemoryFile() as f:
        with f.open(driver="GTiff", width=531, height=471, count=3, dtype="uint8",
                    crs="EPSG:32615", transform=from_origin(450000, 4650000, 1, 1)) as geo:
            geo.write(pixels.transpose(2, 0, 1))
        raw = f.read()
    ids = []
    for day in ("2023-09-02", "2023-09-03"):
        response = requests.post(API+"catalog", files={"image":("test.tif",raw,"image/tiff")},
                                 data={"name":day, "date":day}, timeout=30)
        response.raise_for_status()
        ids.append(response.json()["image_id"])
    task("submit", image=ids[0], name="regression")
    task("enqueue", kind="变化监测", args=ids)
    deadline = time.monotonic()+180
    while time.monotonic()<deadline:
        rows = db.execute("SELECT kind,status,detail,result FROM runs").fetchall()
        building = db.execute("SELECT state,white,total,result FROM tasks").fetchone()
        if building and building[0]=="completed" and len(rows)==3 and all(r[1]=="完成" for r in rows):
            break
        if any(r[1]=="失败" for r in rows) or (building and building[0]=="failed"):
            raise RuntimeError([r[:3] for r in rows])
        time.sleep(.5)
    else:
        raise TimeoutError("Inference did not finish")
    mask = np.asarray(Image.open(io.BytesIO(building[3])))
    assert mask.shape==(471,531) and np.count_nonzero(mask)==building[1]>0
    for kind, _, detail, png in rows:
        values = json.loads(detail)
        result = np.asarray(Image.open(io.BytesIO(png)))
        assert result.shape[:2]==mask.shape
        if kind=="变化监测":
            assert values["橙色新增"]==values["蓝色减少"]==values["边缘待核像素"]==0
            assert values["绿色共有"]==building[1]
        else:
            assert np.isin(result,[0,255]).all()
            assert np.count_nonzero(result)==values["候选"+kind[:2]+"像素"]>0
    print("Three-layer extraction and identical-image checks passed")


if __name__=="__main__":
    with tempfile.TemporaryDirectory() as folder:
        server = subprocess.Popen([ROOT/"build/Release/remote_backend.exe"], cwd=ROOT,
            env=dict(os.environ,REMOTE_TEST_PORT="1",REMOTE_SENSING_DATA_DIR=folder))
        try:
            for _ in range(80):
                if server.poll() is not None:
                    raise RuntimeError("Isolated server failed to start")
                try:
                    requests.get(API+"health",timeout=.5).raise_for_status()
                    if server.poll() is None and (Path(folder)/"catalog.sqlite3").exists():
                        break
                except requests.ConnectionError:
                    time.sleep(.15)
            else:
                raise TimeoutError("Server startup")
            with closing(sqlite3.connect(Path(folder)/"catalog.sqlite3")) as db:
                check(db)
        finally:
            server.terminate()
            server.wait(timeout=10)
