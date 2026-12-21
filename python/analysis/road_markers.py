import base64

import numpy as np
import streamlit as st

road_map = st.components.v2.component(
    "road_marker",
    html='<img alt="道路模拟图，选择工具后点击标注" draggable="false"><canvas aria-hidden="true"></canvas>',
    css="""
    img {display:block;width:100%;height:auto;cursor:crosshair;touch-action:manipulation}
    canvas {position:absolute;inset:0;width:100%;height:100%;pointer-events:none}
    """,
    js="""
    export default function({parentElement, data, setTriggerValue}) {
        const image = parentElement.querySelector("img");
        const canvas = parentElement.querySelector("canvas");
        image.parentElement.style.position = "relative";
        canvas.width = data.width;
        canvas.height = data.height;
        const ctx = canvas.getContext("2d");
        if (image.dataset.version !== data.version) {
            image.src = "data:image/png;base64," + data.png;
            image.dataset.version = data.version;
        }
        const pending = (image.pending || []).filter(p => p[0] > data.ack);
        image.pending = pending;
        function draw([id, tool, x, y]) {
            ctx.beginPath();
            ctx.arc(x,y,tool === "阻断" ? data.radius : 8,0,Math.PI*2);
            ctx.fillStyle = {"阻断":"#ed414f99","起点":"#2158ff","终点":"#ff48ae"}[tool];
            ctx.fill();
            ctx.lineWidth = 2;
            ctx.strokeStyle = "#fff";
            ctx.stroke();
        }
        pending.forEach(draw);
        image.onclick = event => {
            const rect = image.getBoundingClientRect();
            if (!rect.width || !rect.height) return;
            const x = Math.floor((event.clientX - rect.left) * data.width / rect.width);
            const y = Math.floor((event.clientY - rect.top) * data.height / rect.height);
            const id = Math.max(image.serial || 0, data.ack) + 1;
            image.serial = id;
            const mark = [id,data.tool,x,y];
            draw(mark);
            pending.push(mark);
            clearTimeout(image.timer);
            image.timer = setTimeout(() => setTriggerValue("mark", pending.slice()), 90);
        };
    }
    """,
)


def add_mark(history, tool, x, y, roads):
    h, w = roads.shape
    if tool not in ("阻断", "起点", "终点") or not (0 <= x < w and 0 <= y < h):
        return "请选择图内位置。"
    if tool != "阻断" and not roads[y, x]:
        top, left = max(0, y-15), max(0, x-15)
        ys, xs = np.nonzero(roads[top:y+16, left:x+16])
        distance = (ys + top - y)**2 + (xs + left - x)**2
        if not len(distance) or distance.min() > 225:
            return "附近没有识别到道路，请在蓝灰色道路上点选。"
        i = distance.argmin()
        x, y = int(xs[i]+left), int(ys[i]+top)
    if len(history) >= 64:
        return "已达到 64 次标注，请撤销或重置后继续。"
    history.append((tool, x, y))


def controls(pid, roads):
    h, w = roads.shape
    history = st.session_state.setdefault(f"marks_{pid}", [])
    tool = st.radio("图上标注", ["阻断", "起点", "终点"], horizontal=True, key=f"tool_{pid}")
    slider, undo, reset = st.columns([3, 1, 1], vertical_alignment="center")
    radius = slider.slider("阻断半径（像素）", 1, 100, 10, key=f"radius_{pid}")
    if undo.button("撤销", key=f"undo_{pid}", disabled=not history):
        history.pop()
    if reset.button("重置", key=f"reset_{pid}", disabled=not history):
        history.clear()
    with st.expander("精确输入坐标"):
        with st.form(f"coordinate_{pid}"):
            col, row = st.columns(2)
            x = col.number_input("列 X", 0, w-1)
            y = row.number_input("行 Y", 0, h-1)
            if st.form_submit_button("添加标注"):
                error = add_mark(history, tool, x, y, roads)
                if error:
                    st.warning(error)

    blocks = [(x,y) for kind,x,y in history if kind == "阻断"]
    points = {kind:(x,y) for kind,x,y in history if kind != "阻断"}
    params = {}
    if blocks:
        params.update(blocks=" ".join(f"{x} {y}" for x,y in blocks), radius=radius)
    if points:
        start, end = st.session_state[f"auto_points_{pid}"]
        params["sx"], params["sy"] = points.get("起点", start)
        params["ex"], params["ey"] = points.get("终点", end)
    return tool, blocks, params


def receive_marks(pid, roads):
    state = st.session_state
    marks = state[f"road_map_{pid}"].mark or []
    for serial, tool, x, y in marks:
        if serial <= state.get(f"ack_{pid}", 0):
            continue
        state[f"ack_{pid}"] = serial
        error = add_mark(state[f"marks_{pid}"], tool, x, y, roads)
        if error:
            state[f"warning_{pid}"] = error


def mark_image(pid, png, roads, tool):
    h, w = roads.shape
    road_map(key=f"road_map_{pid}", on_mark_change=lambda: receive_marks(pid, roads),
             data=dict(png=base64.b64encode(png).decode("ascii"),
                       version=str(hash(png)), radius=st.session_state[f"radius_{pid}"],
                       ack=st.session_state.get(f"ack_{pid}", 0),
                       width=w, height=h, tool=tool))
    warning = st.session_state.pop(f"warning_{pid}", None)
    if warning:
        st.warning(warning)
