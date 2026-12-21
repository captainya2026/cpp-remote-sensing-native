from contextlib import closing
import io
from pathlib import Path

import altair as alt
import pandas as pd
import numpy as np
import requests
import streamlit as st
from PIL import Image, ImageOps

from analysis.analysis_lab import spectral
from services import survey_engine as engine


def exg_values(raw):
    with Image.open(io.BytesIO(raw)) as source:
        if source.format not in ("PNG", "JPEG", "BMP", "WEBP", "TIFF"):
            raise ValueError("不支持的影像格式")
        if source.mode.startswith(("I", "F")):
            raise ValueError("请先将高位深影像转换为 8 位 RGB。")
        image = ImageOps.exif_transpose(source).convert("RGBA")
    rgba = np.asarray(image)
    values = np.empty(rgba.shape[:2], dtype=np.float32)
    rows = max(1, 524288 // image.width)
    for y in range(0, image.height, rows):
        block = rgba[y:y + rows]
        values[y:y + rows] = spectral(block, "ExG")[0]
    values[rgba[:, :, 3] == 0] = np.nan
    if not np.isfinite(values).any():
        raise ValueError("影像完全透明，请选择包含有效像素的图片。")
    return image, values


def classify(values, threshold):
    selected = values > threshold
    mask = np.empty((*values.shape, 3), dtype=np.uint8)
    mask[:] = (166, 174, 180)
    mask[selected] = (35, 163, 84)
    return mask, int(selected.sum()), int(np.isfinite(values).sum())


@st.fragment
def vegetation(items, describe):
    source = st.radio("植被分析来源", ["模板案例", "上传自己的影像", "影像库"],
                      horizontal=True, key="exg_source")
    raw = None
    if source == "模板案例":
        raw = Path(__file__).with_name("assets").joinpath("ames.png").read_bytes()
    elif source == "上传自己的影像":
        upload = st.file_uploader("选择 JPG 或 PNG", type=["jpg", "jpeg", "png"], key="exg_file")
        if upload is not None:
            raw = upload.getvalue()
    else:
        key = st.selectbox("选择影像", list(items), format_func=describe,
                           key="exg_asset", index=None, placeholder="从影像库选择")
        if key is not None:
            with closing(engine.connect()) as connection:
                row = connection.execute("SELECT original FROM images WHERE id=?", (key,)).fetchone()
            if row is None:
                st.warning("影像已删除，请重新选择。")
                return
            raw = row["original"]
    if raw is None:
        st.session_state.pop("exg_last", None)
        return

    previous = st.session_state.get("exg_last")
    if previous is None or previous[0] != raw:
        try:
            image, values = exg_values(raw)
        except requests.RequestException:
            st.error("无法连接光谱计算服务，请检查 C++ 后端。")
            return
        except (OSError, SyntaxError, Image.DecompressionBombError):
            st.error("影像读取失败，请检查文件格式和完整性。")
            return
        except ValueError as error:
            st.error(str(error))
            return
        st.session_state.exg_last = raw, image, values
    else:
        _, image, values = previous

    threshold = st.slider("ExG 阈值", -510, 510, 30, key="exg_threshold")
    mask, count, total = classify(values, threshold)
    left, right = st.columns(2)
    left.image(image, caption="原始影像", width="stretch")
    right.image(mask, caption=f"绿色为疑似植被（2G − R − B > {threshold}），其余为灰色", width="stretch")
    size, pixels, ratio = st.columns(3)
    size.metric("宽 × 高（像素）", f"{image.width} × {image.height}")
    pixels.metric("疑似植被像素", f"{count:,}")
    ratio.metric("疑似植被覆盖率", f"{100 * count / total:.2f}%")
    if total != values.size:
        st.caption(f"覆盖率按 {total:,} 个有效像素计算，排除完全透明区域。")
    report(values, threshold, mask)


def summarize(values, threshold):
    hist = np.zeros(1021, dtype=np.int64)
    rows = []
    names = (("左上","上方中央","右上"),("左侧中部","中心","右侧中部"),("左下","下方中央","右下"))
    for i, strip in enumerate(np.array_split(values, 3)):
        for j, block in enumerate(np.array_split(strip, 3, axis=1)):
            pixels = block[np.isfinite(block)].astype(np.int16)
            hist += np.bincount(pixels + 510, minlength=1021)
            count = int((pixels > threshold).sum())
            rows.append({"位置": names[i][j], "行": i, "列": j,
                         "有效像素": pixels.size, "疑似植被像素": count,
                         "覆盖率": count / pixels.size if pixels.size else None,
                         "平均ExG": float(pixels.mean()) if pixels.size else None})
    curve = 1 - hist.cumsum() / hist.sum()
    return pd.DataFrame(rows), curve, hist


def report(values, threshold, mask):
    zones, curve, hist = summarize(values, threshold)
    valid = zones.dropna(subset=["覆盖率"])
    hi, lo = valid.loc[valid.覆盖率.idxmax()], valid.loc[valid.覆盖率.idxmin()]
    lower, upper = max(-510, threshold - 10), min(510, threshold + 10)
    change = curve[lower + 510] - curve[upper + 510]
    st.divider()
    left, right = st.columns(2)
    with left:
        st.subheader("分区覆盖率")
        grid = alt.Chart(zones).encode(
            x=alt.X("列:O", axis=None), y=alt.Y("行:O", axis=None),
            tooltip=["位置", "有效像素", "疑似植被像素", alt.Tooltip("覆盖率:Q", format=".2%"),
                     alt.Tooltip("平均ExG:Q", format=".1f")])
        cells = grid.mark_rect(stroke="white", strokeWidth=3).encode(
            color=alt.Color("覆盖率:Q", scale=alt.Scale(domain=[0,1], range=["#eaf6f3","#006653"]), legend=None))
        labels = grid.mark_text(fontSize=16).encode(text=alt.Text("覆盖率:Q", format=".1%"),
            color=alt.condition("datum['覆盖率'] > 0.56", alt.value("white"), alt.value("#163849")))
        st.altair_chart((cells + labels).properties(height=215), width="stretch")
        if hi.覆盖率 > lo.覆盖率:
            st.write(f"{hi.位置}最高，{lo.位置}最低，相差 **{100*(hi.覆盖率-lo.覆盖率):.1f} 个百分点**。")
        else:
            st.write(f"有数据的 {len(valid)} 个分区覆盖率相同。")
    with right:
        st.subheader("阈值与覆盖率")
        occupied = np.flatnonzero(hist) - 510
        start = max(-510, min(int(occupied[0]),lower) - 5)
        stop = min(510, max(int(occupied[-1]),upper) + 5)
        thresholds = np.arange(start,stop+1)
        data = pd.DataFrame({"阈值": thresholds, "覆盖率":curve[thresholds+510]})
        line = alt.Chart(data).encode(
            x=alt.X("阈值:Q", scale=alt.Scale(zero=False)),
            y=alt.Y("覆盖率:Q", axis=alt.Axis(format=".0%"), scale=alt.Scale(domain=[0,1])),
            tooltip=["阈值",alt.Tooltip("覆盖率:Q",format=".2%")])
        dot = line.transform_filter(alt.datum["阈值"] == threshold).mark_circle(size=100,color="#cb650b")
        st.altair_chart((line.mark_line(color="#087b70",strokeWidth=3) + dot).properties(height=215), width="stretch")
        st.write(f"阈值从 {lower} 调至 {upper}，覆盖率从 {curve[lower+510]:.2%} 降至 {curve[upper+510]:.2%}，变化 **{change*100:.2f} 个百分点**。" if change else f"阈值在 {lower} 至 {upper} 之间变化时，覆盖率保持不变。")

    export = zones.drop(columns=["行","列"]).copy()
    export.insert(1,"阈值",threshold)
    export["覆盖率（%）"] = (export.pop("覆盖率")*100).round(2)
    export["平均ExG"] = export["平均ExG"].round(2)
    with st.expander("分区明细与指数分布"):
        st.dataframe(export,hide_index=True)
        distribution = pd.DataFrame({"ExG":thresholds,"像素数":hist[thresholds+510]})
        bars = alt.Chart(distribution).mark_bar(color="#098475").encode(
            x=alt.X("ExG:Q", bin=alt.Bin(maxbins=50), axis=alt.Axis(tickCount=10)),
            y=alt.Y("sum(像素数):Q", title="像素数"),
            tooltip=[alt.Tooltip("ExG:Q", bin=alt.Bin(maxbins=50)), alt.Tooltip("sum(像素数):Q", title="像素数")])
        st.altair_chart(bars.properties(height=180), width="stretch")
        st.caption("按原图位置分区。ExG 反映绿色程度，绿色屋顶等非植被也可能被选中。")
    buf = io.BytesIO()
    Image.fromarray(mask).save(buf, "PNG", compress_level=1)
    a,b = st.columns(2)
    a.download_button("下载植被掩膜",buf.getvalue(),f"ExG-{threshold}.png","image/png",on_click="ignore")
    b.download_button("下载分区统计",export.to_csv(index=False).encode("utf-8-sig"),
                      f"ExG-{threshold}.csv","text/csv",on_click="ignore")
