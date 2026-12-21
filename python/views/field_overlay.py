import io

import numpy as np
import streamlit as st
from PIL import Image, ImageFilter
from services import survey_engine as engine


@st.cache_data(max_entries=10, show_spinner=False)
def partition(image, mask, level):
    response = engine.requests.post(engine.API + "/masks/parcels",
        params={"level":level}, files={"image":("image.png",image), "mask":("mask.png",mask)},
        timeout=60)
    response.raise_for_status()
    return response.content


def controls(image, mask, key):
    level = st.radio("田块边界", ["粗分","标准","精细","关闭"], index=1,
                     horizontal=True, key=f"partition-{key}")
    if level=="关闭":
        return None
    try:
        raw = partition(image,mask,["粗分","标准","精细"].index(level))
        labels = np.asarray(Image.open(io.BytesIO(raw)),dtype=np.uint16)
    except (engine.requests.RequestException, OSError):
        st.warning("田块划分暂不可用，保留耕地提取结果。")
        return None
    sizes = np.bincount(labels.ravel())
    ids = np.flatnonzero(sizes[1:])+1
    if not len(ids):
        st.info("未找到足够连续的田界，可切换精细模式或对照原图。")
        return None
    edge = np.zeros_like(labels, dtype=bool)
    edge[:,1:] |= labels[:,1:]!=labels[:,:-1]
    edge[:,:-1] |= labels[:,1:]!=labels[:,:-1]
    edge[1:,:] |= labels[1:,:]!=labels[:-1,:]
    edge[:-1,:] |= labels[1:,:]!=labels[:-1,:]
    edge &= labels!=0
    review = labels>=32768
    yellow = Image.fromarray(edge & ~review).convert("L")
    pink = Image.fromarray(edge & review).convert("L")
    n = int((ids>=32768).sum())
    st.caption(f"黄色 · 模型支持 {len(ids)-n} 块　粉色 · 需复核 {n} 块")
    return yellow, pink, raw, sizes, ids


def outline(image, fields):
    if fields is None:
        return image
    out = image.copy()
    for layer in fields[:2]:
        out.paste("#16332f", mask=layer.filter(ImageFilter.MaxFilter(3)))
    for layer,color in zip(fields[:2],["#ffdf54","#ff86b5"]):
        out.paste(color, mask=layer)
    return out


def downloads(fields, picture, key):
    if fields is None:
        return
    _,_,raw,sizes,ids=fields
    with st.expander("田块明细与导出"):
        st.caption("边界根据原图中的直线和田埂推断。粉色区的耕地掩膜覆盖不足一半，未追加到耕地面积。")
        st.dataframe([{"分区编号":int(i),"标记":"需复核" if i>=32768 else "模型支持",
                       "分区像素":int(sizes[i])} for i in ids],hide_index=True)
        output=io.BytesIO()
        picture.save(output,"PNG")
        st.download_button("下载田界叠加图",output.getvalue(),f"{key}-fields.png","image/png",key=f"map-{key}")
        st.download_button("下载分区编号图（16 位）",raw,f"{key}-ids.png","image/png",key=f"ids-{key}")
