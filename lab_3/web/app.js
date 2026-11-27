/**
 * TinyCanvas Lab03 前端交互与二维笛卡尔坐标系可视化脚本。
 * 通过 HTTP 接口与 app/server.cpp 通信，驱动 src/ 中的 Canvas、Point、Rectangle
 * 数据结构操作，并将结果实时渲染到 HTML5 Canvas 与列表面板中。
 */

(() => {
    "use strict";

    /**
     * 前端视图状态对象，仅用于界面渲染与高亮，不替代后端 Canvas 真实状态。
     */
    const uiState = {
        canvasData: {
            canvasName: "TinyCanvas-Lab03",
            shapeCount: 0,
            pointCount: 0,
            rectangleCount: 0,
            totalArea: 0,
            totalPerimeter: 0,
            viewportLimit: 10,
            points: [],
            rectangles: []
        },
        selectedId: null,
        selectedShape: null,
        autoFitViewport: true,
        manualViewportLimit: 10
    };

    const canvasEl = document.getElementById("cartesian-canvas");
    const ctx = canvasEl.getContext("2d");

    /**
     * 将数值格式化为最多保留两位小数的简洁文本，消除末尾多余的零。
     * @param {number} value 待格式化的数值。
     * @return {string} 格式化后的字符串。
     */
    function formatNum(value) {
        const num = Number(value);
        if (!Number.isFinite(num)) {
            return "0";
        }
        const clean = Math.abs(num) < 1e-9 ? 0 : num;
        return Number(clean.toFixed(2)).toString();
    }

    /**
     * 对字符串进行 HTML 转义，防止插入 DOM 时产生标签注入问题。
     * @param {string} text 原始文本。
     * @return {string} 安全的 HTML 文本。
     */
    function escapeHtml(text) {
        const div = document.createElement("div");
        div.textContent = String(text ?? "");
        return div.innerHTML;
    }

    /**
     * 更新顶部状态横幅并在右侧操作日志面板追加一条记录。
     * @param {boolean} ok 操作是否成功。
     * @param {string} message 后端返回的中文提示信息。
     */
    function recordStatusAndLog(ok, message) {
        const banner = document.getElementById("status-banner");
        const badge = document.getElementById("status-badge");
        const msgEl = document.getElementById("status-message");

        banner.className = "status-banner " + (ok ? "success" : "error");
        badge.textContent = ok ? "操作成功" : "校验拦截";
        msgEl.textContent = message;

        const logList = document.getElementById("operation-log");
        const item = document.createElement("div");
        item.className = "log-entry " + (ok ? "ok" : "err");

        const now = new Date();
        const timeStr = now.toTimeString().slice(0, 8);
        item.innerHTML =
            `<span class="log-time">[${escapeHtml(timeStr)}]</span>` +
            `<span>${escapeHtml(message)}</span>`;
        logList.prepend(item);
    }

    /**
     * 向后端 C++ 服务发送 HTTP 请求，并统一更新前端画布状态与日志。
     * @param {string} path API 路径（例如 "/api/rectangles"）。
     * @param {string} method HTTP 方法（"GET" 或 "POST"）。
     * @param {Object<string, string|number>} [params] 请求参数键值对。
     * @param {boolean} [silentLog=false] 是否静默同步而不写入操作日志。
     * @return {Promise<Object|null>} 后端返回的 JSON 对象；网络异常时返回 null。
     */
    async function requestApi(path, method = "GET", params = {}, silentLog = false) {
        try {
            let url = path;
            const options = { method, headers: {} };

            if (method === "GET") {
                const query = new URLSearchParams();
                Object.entries(params).forEach(([k, v]) => {
                    if (v !== undefined && v !== null) {
                        query.set(k, String(v));
                    }
                });
                const qs = query.toString();
                if (qs) {
                    url += "?" + qs;
                }
            } else {
                const body = new URLSearchParams();
                Object.entries(params).forEach(([k, v]) => {
                    if (v !== undefined && v !== null) {
                        body.set(k, String(v));
                    }
                });
                options.headers["Content-Type"] = "application/x-www-form-urlencoded;charset=UTF-8";
                options.body = body.toString();
            }

            const response = await fetch(url, options);
            const data = await response.json();

            if (data && data.state) {
                uiState.canvasData = data.state;
            }
            if (data && data.shape) {
                uiState.selectedShape = data.shape;
                uiState.selectedId = data.shape.id;
                populateEditForms(data.shape);
            } else if (uiState.selectedId) {
                syncSelectedShapeFromState();
            }

            if (!silentLog && data && data.message) {
                recordStatusAndLog(Boolean(data.ok), data.message);
            } else if (silentLog && data && data.message) {
                const banner = document.getElementById("status-banner");
                const badge = document.getElementById("status-badge");
                const msgEl = document.getElementById("status-message");
                banner.className = "status-banner info";
                badge.textContent = "已同步";
                msgEl.textContent = data.message;
            }

            renderAll();
            return data;
        } catch (error) {
            recordStatusAndLog(false, "无法连接本地 C++ 服务，请确认 server 已启动：" + error.message);
            return null;
        }
    }

    /**
     * 当画布状态更新后，根据已选中的编号同步更新当前选中图形的最新属性；
     * 若该图形已被删除，则清空选中状态。
     */
    function syncSelectedShapeFromState() {
        const id = uiState.selectedId;
        if (!id) {
            uiState.selectedShape = null;
            return;
        }
        const foundRect = uiState.canvasData.rectangles.find((r) => r.id === id);
        if (foundRect) {
            uiState.selectedShape = foundRect;
            return;
        }
        const foundPoint = uiState.canvasData.points.find((p) => p.id === id);
        if (foundPoint) {
            uiState.selectedShape = foundPoint;
            return;
        }
        uiState.selectedId = null;
        uiState.selectedShape = null;
    }

    /**
     * 计算当前视口的半边长 L。
     * 开启自动扩容时使用后端根据图形包围盒计算的 viewportLimit（最小为 10）；
     * 关闭自动扩容时使用用户手动缩放的视口范围。
     * @return {number} 当前生效的视口半边长 L。
     */
    function getEffectiveViewportLimit() {
        if (uiState.autoFitViewport) {
            return Math.max(10, Number(uiState.canvasData.viewportLimit) || 10);
        }
        return Math.max(2, uiState.manualViewportLimit);
    }

    /**
     * 将二维世界笛卡尔坐标 (x, y) 转换为 HTML5 Canvas 像素坐标 (px, py)。
     * 世界坐标系以画布中心为原点 (0,0)，x 轴向右，y 轴向上。
     * @param {number} worldX 世界横坐标。
     * @param {number} worldY 世界纵坐标。
     * @param {Object} metrics 视口像素映射参数对象。
     * @return {{px: number, py: number}} 对应的屏幕像素坐标。
     */
    function worldToScreen(worldX, worldY, metrics) {
        return {
            px: metrics.originX + worldX * metrics.scale,
            py: metrics.originY - worldY * metrics.scale
        };
    }

    /**
     * 将 HTML5 Canvas 像素坐标 (px, py) 逆转换为二维世界笛卡尔坐标 (x, y)。
     * @param {number} px 屏幕像素横坐标。
     * @param {number} py 屏幕像素纵坐标。
     * @param {Object} metrics 视口像素映射参数对象。
     * @return {{x: number, y: number}} 对应的世界笛卡尔坐标。
     */
    function screenToWorld(px, py, metrics) {
        return {
            x: (px - metrics.originX) / metrics.scale,
            y: (metrics.originY - py) / metrics.scale
        };
    }

    /**
     * 计算当前 Canvas 元素的几何映射参数（中心原点像素位置与每单位长度像素数）。
     * @param {number} width 画布 CSS 像素宽度。
     * @param {number} height 画布 CSS 像素高度。
     * @return {{originX: number, originY: number, scale: number, limit: number}} 映射参数。
     */
    function computeCanvasMetrics(width, height) {
        const limit = getEffectiveViewportLimit();
        const padding = 38;
        const usableSize = Math.max(80, Math.min(width, height) - padding * 2);
        const scale = usableSize / (2 * limit);
        return {
            originX: width / 2,
            originY: height / 2,
            scale,
            limit
        };
    }

    /**
     * 渲染二维笛卡尔坐标系网格、坐标轴、[-10, 10] 初始视口参考框以及全部矩形与独立点。
     */
    function renderCartesianCanvas() {
        const rect = canvasEl.parentElement.getBoundingClientRect();
        const dpr = window.devicePixelRatio || 1;
        const width = Math.max(300, Math.floor(rect.width));
        const height = Math.max(300, Math.floor(rect.height));

        if (canvasEl.width !== width * dpr || canvasEl.height !== height * dpr) {
            canvasEl.width = width * dpr;
            canvasEl.height = height * dpr;
        }

        ctx.save();
        ctx.scale(dpr, dpr);
        ctx.clearRect(0, 0, width, height);

        const metrics = computeCanvasMetrics(width, height);
        const limit = metrics.limit;

        // 计算合适的网格刻度步长
        let step = 1;
        if (limit > 50) {
            step = 10;
        } else if (limit > 25) {
            step = 5;
        } else if (limit > 12) {
            step = 2;
        }

        // 1. 绘制视口边界与背景网格
        const topLeft = worldToScreen(-limit, limit, metrics);
        const bottomRight = worldToScreen(limit, -limit, metrics);
        const boxW = bottomRight.px - topLeft.px;
        const boxH = bottomRight.py - topLeft.py;

        ctx.fillStyle = "#ffffff";
        ctx.fillRect(topLeft.px, topLeft.py, boxW, boxH);

        ctx.lineWidth = 1;
        for (let v = -Math.floor(limit); v <= Math.floor(limit); v += 1) {
            if (v === 0) {
                continue;
            }
            const isMajor = v % step === 0;
            if (!isMajor && limit > 20) {
                continue;
            }
            ctx.strokeStyle = isMajor ? "#e2e8f0" : "#f1f5f9";

            const pVert = worldToScreen(v, 0, metrics);
            ctx.beginPath();
            ctx.moveTo(pVert.px, topLeft.py);
            ctx.lineTo(pVert.px, bottomRight.py);
            ctx.stroke();

            const pHoriz = worldToScreen(0, v, metrics);
            ctx.beginPath();
            ctx.moveTo(topLeft.px, pHoriz.py);
            ctx.lineTo(bottomRight.px, pHoriz.py);
            ctx.stroke();
        }

        // 当视口因图形超出 [-10, 10] 自动扩容时，用虚线标出设计文档初始 [-10, 10] 视口框
        if (limit > 10) {
            const initTL = worldToScreen(-10, 10, metrics);
            const initBR = worldToScreen(10, -10, metrics);
            ctx.save();
            ctx.setLineDash([5, 4]);
            ctx.strokeStyle = "#94a3b8";
            ctx.lineWidth = 1.2;
            ctx.strokeRect(
                initTL.px,
                initTL.py,
                initBR.px - initTL.px,
                initBR.py - initTL.py
            );
            ctx.fillStyle = "#64748b";
            ctx.font = "11px -apple-system, sans-serif";
            ctx.fillText("初始视口 [-10, 10]²", initTL.px + 6, initTL.py + 14);
            ctx.restore();
        }

        // 视口外框
        ctx.strokeStyle = "#cbd5e1";
        ctx.lineWidth = 1.5;
        ctx.strokeRect(topLeft.px, topLeft.py, boxW, boxH);

        // 2. 绘制 X 轴与 Y 轴及箭头
        ctx.strokeStyle = "#334155";
        ctx.fillStyle = "#334155";
        ctx.lineWidth = 1.6;

        // X 轴
        ctx.beginPath();
        ctx.moveTo(topLeft.px, metrics.originY);
        ctx.lineTo(bottomRight.px, metrics.originY);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(bottomRight.px, metrics.originY);
        ctx.lineTo(bottomRight.px - 8, metrics.originY - 4);
        ctx.lineTo(bottomRight.px - 8, metrics.originY + 4);
        ctx.closePath();
        ctx.fill();

        // Y 轴
        ctx.beginPath();
        ctx.moveTo(metrics.originX, bottomRight.py);
        ctx.lineTo(metrics.originX, topLeft.py);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(metrics.originX, topLeft.py);
        ctx.lineTo(metrics.originX - 4, topLeft.py + 8);
        ctx.lineTo(metrics.originX + 4, topLeft.py + 8);
        ctx.closePath();
        ctx.fill();

        // 坐标刻度值与轴名称
        ctx.font = "11px SFMono-Regular, Consolas, monospace";
        ctx.fillStyle = "#475569";
        for (let v = -Math.floor(limit); v <= Math.floor(limit); v += step) {
            if (v === 0) {
                continue;
            }
            const px = worldToScreen(v, 0, metrics).px;
            ctx.fillText(String(v), px - 6, metrics.originY + 15);

            const py = worldToScreen(0, v, metrics).py;
            ctx.fillText(String(v), metrics.originX + 6, py + 4);
        }
        ctx.font = "bold 12px -apple-system, sans-serif";
        ctx.fillText("+X", bottomRight.px - 22, metrics.originY - 8);
        ctx.fillText("+Y", metrics.originX + 8, topLeft.py + 14);
        ctx.fillText("(0,0)", metrics.originX + 5, metrics.originY + 14);

        // 原点 (0,0) 红点标记
        ctx.fillStyle = "#dc2626";
        ctx.beginPath();
        ctx.arc(metrics.originX, metrics.originY, 3.5, 0, Math.PI * 2);
        ctx.fill();

        // 3. 绘制全部矩形（左下角 (x, y)，向右延伸 width，向上延伸 height）
        uiState.canvasData.rectangles.forEach((rectObj) => {
            const isSelected = uiState.selectedId === rectObj.id;
            const bottomLeft = worldToScreen(rectObj.x, rectObj.y, metrics);
            const topRight = worldToScreen(
                rectObj.x + rectObj.width,
                rectObj.y + rectObj.height,
                metrics
            );
            const rx = bottomLeft.px;
            const ry = topRight.py;
            const rw = topRight.px - bottomLeft.px;
            const rh = bottomLeft.py - topRight.py;

            ctx.fillStyle = isSelected
                ? "rgba(245, 158, 11, 0.24)"
                : "rgba(37, 99, 235, 0.16)";
            ctx.strokeStyle = isSelected ? "#d97706" : "#2563eb";
            ctx.lineWidth = isSelected ? 2.5 : 1.8;

            ctx.fillRect(rx, ry, rw, rh);
            ctx.strokeRect(rx, ry, rw, rh);

            // 标记矩形左下角锚点 position_
            ctx.fillStyle = isSelected ? "#d97706" : "#1d4ed8";
            ctx.beginPath();
            ctx.arc(bottomLeft.px, bottomLeft.py, 4, 0, Math.PI * 2);
            ctx.fill();

            // 矩形编号与参数标签
            const label = `${rectObj.id} [${formatNum(rectObj.width)}×${formatNum(rectObj.height)}]`;
            ctx.font = "bold 12px -apple-system, sans-serif";
            const textWidth = ctx.measureText(label).width;
            const tagX = rx + 5;
            const tagY = ry + 16;

            ctx.fillStyle = "rgba(255, 255, 255, 0.88)";
            ctx.fillRect(tagX - 3, tagY - 12, textWidth + 6, 16);
            ctx.fillStyle = isSelected ? "#b45309" : "#1e3a8a";
            ctx.fillText(label, tagX, tagY);
        });

        // 4. 绘制全部独立点
        uiState.canvasData.points.forEach((ptObj) => {
            const isSelected = uiState.selectedId === ptObj.id;
            const screenPt = worldToScreen(ptObj.x, ptObj.y, metrics);

            if (isSelected) {
                ctx.strokeStyle = "rgba(245, 158, 11, 0.45)";
                ctx.lineWidth = 2;
                ctx.beginPath();
                ctx.arc(screenPt.px, screenPt.py, 10, 0, Math.PI * 2);
                ctx.stroke();
            }

            ctx.fillStyle = isSelected ? "#d97706" : "#0f766e";
            ctx.beginPath();
            ctx.arc(screenPt.px, screenPt.py, 5, 0, Math.PI * 2);
            ctx.fill();
            ctx.strokeStyle = "#ffffff";
            ctx.lineWidth = 1.5;
            ctx.stroke();

            const label = `${ptObj.id} (${formatNum(ptObj.x)}, ${formatNum(ptObj.y)})`;
            ctx.font = "bold 12px -apple-system, sans-serif";
            const textW = ctx.measureText(label).width;
            ctx.fillStyle = "rgba(255, 255, 255, 0.9)";
            ctx.fillRect(screenPt.px + 7, screenPt.py - 16, textW + 6, 16);
            ctx.fillStyle = isSelected ? "#b45309" : "#115e59";
            ctx.fillText(label, screenPt.px + 10, screenPt.py - 4);
        });

        ctx.restore();
    }

    /**
     * 更新顶部指标栏的画布名称、图形总数量、点数量、矩形数量、总面积与视口范围显示。
     */
    function renderTopMetrics() {
        const state = uiState.canvasData;
        const limit = getEffectiveViewportLimit();
        document.getElementById("metric-canvas-name").textContent = state.canvasName;
        document.getElementById("metric-shape-count").textContent = String(state.shapeCount);
        document.getElementById("metric-point-count").textContent = String(state.pointCount);
        document.getElementById("metric-rect-count").textContent = String(state.rectangleCount);
        document.getElementById("metric-total-area").textContent = formatNum(state.totalArea);
        document.getElementById("metric-viewport").textContent =
            `[-${formatNum(limit)}, ${formatNum(limit)}]²`;
    }

    /**
     * 渲染右侧“图形完整信息 (Inspector)”面板，展示当前查询或选中图形的全部属性。
     */
    function renderInspector() {
        const box = document.getElementById("shape-inspector");
        const shape = uiState.selectedShape;
        if (!shape) {
            box.className = "inspector-box empty";
            box.textContent =
                "尚未选中或查询图形。可在左侧输入编号点击“查找完整信息”，或在画布/列表中点击任意图形。";
            return;
        }

        box.className = "inspector-box";
        if (shape.type === "rectangle") {
            box.innerHTML = `
                <div><strong>矩形 (Rectangle)</strong> — 编号 <code>${escapeHtml(shape.id)}</code></div>
                <div class="inspector-grid">
                    <div class="inspector-field">
                        <span>左下角位置 getPosition()</span>
                        <strong>(${formatNum(shape.x)}, ${formatNum(shape.y)})</strong>
                    </div>
                    <div class="inspector-field">
                        <span>宽度 × 高度</span>
                        <strong>${formatNum(shape.width)} × ${formatNum(shape.height)}</strong>
                    </div>
                    <div class="inspector-field">
                        <span>面积 getArea() const</span>
                        <strong>${formatNum(shape.area)}</strong>
                    </div>
                    <div class="inspector-field">
                        <span>周长 getPerimeter() const</span>
                        <strong>${formatNum(shape.perimeter)}</strong>
                    </div>
                </div>
            `;
        } else {
            box.innerHTML = `
                <div><strong>独立点 (Point)</strong> — 编号 <code>${escapeHtml(shape.id)}</code></div>
                <div class="inspector-grid">
                    <div class="inspector-field">
                        <span>横坐标 getX() const</span>
                        <strong>${formatNum(shape.x)}</strong>
                    </div>
                    <div class="inspector-field">
                        <span>纵坐标 getY() const</span>
                        <strong>${formatNum(shape.y)}</strong>
                    </div>
                </div>
            `;
        }
    }

    /**
     * 将选中图形的参数自动填入左侧“查询/删除”和“修改图形属性”表单，方便直接修改或验证。
     * @param {Object} shape 选中的点或矩形数据对象。
     */
    function populateEditForms(shape) {
        if (!shape) {
            return;
        }
        document.getElementById("query-shape-id").value = shape.id;
        if (shape.type === "rectangle") {
            switchEditTab("edit-rect");
            document.getElementById("edit-rect-id").value = shape.id;
            document.getElementById("edit-rect-x").value = formatNum(shape.x);
            document.getElementById("edit-rect-y").value = formatNum(shape.y);
            document.getElementById("edit-rect-w").value = formatNum(shape.width);
            document.getElementById("edit-rect-h").value = formatNum(shape.height);
        } else if (shape.type === "point") {
            switchEditTab("edit-point");
            document.getElementById("edit-point-id").value = shape.id;
            document.getElementById("edit-point-x").value = formatNum(shape.x);
            document.getElementById("edit-point-y").value = formatNum(shape.y);
        }
    }

    /**
     * 渲染右侧 Canvas 内部的 rectangles_ 与 points_ 两个 std::vector 容器列表。
     */
    function renderVectorLists() {
        const state = uiState.canvasData;
        document.getElementById("list-summary-tag").textContent =
            `共 ${state.shapeCount} 项`;
        document.getElementById("rect-vector-count").textContent =
            String(state.rectangles.length);
        document.getElementById("point-vector-count").textContent =
            String(state.points.length);

        const rectContainer = document.getElementById("rectangle-list");
        if (state.rectangles.length === 0) {
            rectContainer.innerHTML = `<p class="empty-hint">rectangles_ 为空（暂无矩形）</p>`;
        } else {
            rectContainer.innerHTML = state.rectangles
                .map((r, idx) => {
                    const selectedClass = uiState.selectedId === r.id ? "selected" : "";
                    return `
                        <div class="shape-item ${selectedClass}" data-id="${escapeHtml(r.id)}">
                            <div class="shape-item-top">
                                <div class="shape-id-group">
                                    <span class="vector-index">[${idx}]</span>
                                    <span class="shape-id-badge">${escapeHtml(r.id)}</span>
                                    <span class="shape-type-pill rect">矩形</span>
                                </div>
                                <div class="shape-item-actions">
                                    <button type="button" class="mini-btn" data-action="find" data-id="${escapeHtml(r.id)}">查找</button>
                                    <button type="button" class="mini-btn danger" data-action="delete" data-id="${escapeHtml(r.id)}">删除</button>
                                </div>
                            </div>
                            <div class="shape-item-meta">
                                位置=(${formatNum(r.x)}, ${formatNum(r.y)}) · 宽=${formatNum(r.width)} 高=${formatNum(r.height)} · 面积=${formatNum(r.area)} 周长=${formatNum(r.perimeter)}
                            </div>
                        </div>
                    `;
                })
                .join("");
        }

        const pointContainer = document.getElementById("point-list");
        if (state.points.length === 0) {
            pointContainer.innerHTML = `<p class="empty-hint">points_ 为空（暂无独立点）</p>`;
        } else {
            pointContainer.innerHTML = state.points
                .map((p, idx) => {
                    const selectedClass = uiState.selectedId === p.id ? "selected" : "";
                    return `
                        <div class="shape-item ${selectedClass}" data-id="${escapeHtml(p.id)}">
                            <div class="shape-item-top">
                                <div class="shape-id-group">
                                    <span class="vector-index">[${idx}]</span>
                                    <span class="shape-id-badge">${escapeHtml(p.id)}</span>
                                    <span class="shape-type-pill point">点</span>
                                </div>
                                <div class="shape-item-actions">
                                    <button type="button" class="mini-btn" data-action="find" data-id="${escapeHtml(p.id)}">查找</button>
                                    <button type="button" class="mini-btn danger" data-action="delete" data-id="${escapeHtml(p.id)}">删除</button>
                                </div>
                            </div>
                            <div class="shape-item-meta">
                                位置=(${formatNum(p.x)}, ${formatNum(p.y)})
                            </div>
                        </div>
                    `;
                })
                .join("");
        }
    }

    /**
     * 统一刷新页面上的所有视图组件（顶部统计栏、详情面板、vector 列表与二维坐标系画布）。
     */
    function renderAll() {
        renderTopMetrics();
        renderInspector();
        renderVectorLists();
        renderCartesianCanvas();
    }

    /**
     * 切换左侧“添加图形”选项卡（添加矩形 vs 添加独立点）。
     * @param {string} target 目标面板标识（"add-rect" 或 "add-point"）。
     */
    function switchAddTab(target) {
        const isRect = target === "add-rect";
        document.getElementById("tab-add-rect").classList.toggle("active", isRect);
        document.getElementById("tab-add-point").classList.toggle("active", !isRect);
        document.getElementById("form-add-rectangle").classList.toggle("hidden", !isRect);
        document.getElementById("form-add-point").classList.toggle("hidden", isRect);
    }

    /**
     * 切换左侧“修改图形属性”选项卡（修改矩形 vs 修改点）。
     * @param {string} target 目标面板标识（"edit-rect" 或 "edit-point"）。
     */
    function switchEditTab(target) {
        const isRect = target === "edit-rect";
        document.getElementById("tab-edit-rect").classList.toggle("active", isRect);
        document.getElementById("tab-edit-point").classList.toggle("active", !isRect);
        document.getElementById("form-edit-rectangle").classList.toggle("hidden", !isRect);
        document.getElementById("form-edit-point").classList.toggle("hidden", isRect);
    }

    /**
     * 在二维画布上根据点击位置检测命中的点或矩形，并触发按编号查找显示完整信息。
     * 优先检测独立点，其次检测包含该坐标的矩形（后添加的在上层）。
     * @param {MouseEvent} event 鼠标点击事件。
     */
    function handleCanvasClick(event) {
        const rect = canvasEl.getBoundingClientRect();
        const px = event.clientX - rect.left;
        const py = event.clientY - rect.top;
        const metrics = computeCanvasMetrics(rect.width, rect.height);
        const world = screenToWorld(px, py, metrics);

        // 1. 检测是否点击了某个独立点（屏幕距离 <= 9px）
        for (let i = uiState.canvasData.points.length - 1; i >= 0; i -= 1) {
            const pt = uiState.canvasData.points[i];
            const sp = worldToScreen(pt.x, pt.y, metrics);
            const dist = Math.hypot(px - sp.px, py - sp.py);
            if (dist <= 9) {
                requestApi("/api/shapes/find", "GET", { id: pt.id });
                return;
            }
        }

        // 2. 检测是否点击了某个矩形内部
        for (let i = uiState.canvasData.rectangles.length - 1; i >= 0; i -= 1) {
            const r = uiState.canvasData.rectangles[i];
            if (
                world.x >= r.x &&
                world.x <= r.x + r.width &&
                world.y >= r.y &&
                world.y <= r.y + r.height
            ) {
                requestApi("/api/shapes/find", "GET", { id: r.id });
                return;
            }
        }
    }

    /**
     * 绑定页面所有表单、按钮、列表项及画布交互事件。
     */
    function bindEvents() {
        // 选项卡切换
        document.getElementById("tab-add-rect").addEventListener("click", () => switchAddTab("add-rect"));
        document.getElementById("tab-add-point").addEventListener("click", () => switchAddTab("add-point"));
        document.getElementById("tab-edit-rect").addEventListener("click", () => switchEditTab("edit-rect"));
        document.getElementById("tab-edit-point").addEventListener("click", () => switchEditTab("edit-point"));

        // 1. 创建新画布
        document.getElementById("form-canvas").addEventListener("submit", async (e) => {
            e.preventDefault();
            const name = document.getElementById("input-canvas-name").value;
            uiState.selectedId = null;
            uiState.selectedShape = null;
            await requestApi("/api/canvas", "POST", { name });
        });

        // 2. 添加矩形
        document.getElementById("form-add-rectangle").addEventListener("submit", async (e) => {
            e.preventDefault();
            await requestApi("/api/rectangles", "POST", {
                id: document.getElementById("add-rect-id").value,
                x: document.getElementById("add-rect-x").value,
                y: document.getElementById("add-rect-y").value,
                width: document.getElementById("add-rect-w").value,
                height: document.getElementById("add-rect-h").value
            });
        });

        // 3. 添加独立点
        document.getElementById("form-add-point").addEventListener("submit", async (e) => {
            e.preventDefault();
            await requestApi("/api/points", "POST", {
                id: document.getElementById("add-point-id").value,
                x: document.getElementById("add-point-x").value,
                y: document.getElementById("add-point-y").value
            });
        });

        // 4. 按编号查找图形
        document.getElementById("form-query-delete").addEventListener("submit", async (e) => {
            e.preventDefault();
            const id = document.getElementById("query-shape-id").value;
            await requestApi("/api/shapes/find", "GET", { id });
        });

        // 5. 按编号删除图形
        document.getElementById("btn-delete-shape").addEventListener("click", async () => {
            const id = document.getElementById("query-shape-id").value;
            await requestApi("/api/shapes/delete", "POST", { id });
        });

        // 6. 修改矩形属性
        document.getElementById("form-edit-rectangle").addEventListener("submit", async (e) => {
            e.preventDefault();
            await requestApi("/api/rectangles/update", "POST", {
                id: document.getElementById("edit-rect-id").value,
                x: document.getElementById("edit-rect-x").value,
                y: document.getElementById("edit-rect-y").value,
                width: document.getElementById("edit-rect-w").value,
                height: document.getElementById("edit-rect-h").value
            });
        });

        // 7. 修改点属性
        document.getElementById("form-edit-point").addEventListener("submit", async (e) => {
            e.preventDefault();
            await requestApi("/api/points/update", "POST", {
                id: document.getElementById("edit-point-id").value,
                x: document.getElementById("edit-point-x").value,
                y: document.getElementById("edit-point-y").value
            });
        });

        // 8. 右侧 vector 列表点击委托（支持点击整行选中、点击“查找”或“删除”）
        const handleListClick = async (event) => {
            const btn = event.target.closest("button[data-action]");
            if (btn) {
                event.stopPropagation();
                const action = btn.getAttribute("data-action");
                const id = btn.getAttribute("data-id");
                if (action === "find") {
                    await requestApi("/api/shapes/find", "GET", { id });
                } else if (action === "delete") {
                    await requestApi("/api/shapes/delete", "POST", { id });
                }
                return;
            }
            const row = event.target.closest(".shape-item[data-id]");
            if (row) {
                const id = row.getAttribute("data-id");
                await requestApi("/api/shapes/find", "GET", { id });
            }
        };
        document.getElementById("rectangle-list").addEventListener("click", handleListClick);
        document.getElementById("point-list").addEventListener("click", handleListClick);

        // 9. 课程验收测试用例快捷按钮（T1 / T2 / T3）
        document.getElementById("btn-preset-t1").addEventListener("click", async () => {
            await requestApi("/api/rectangles", "POST", {
                id: "R01",
                x: 0,
                y: 0,
                width: 4,
                height: 3
            });
            await requestApi("/api/rectangles", "POST", {
                id: "R02",
                x: 2,
                y: 1,
                width: 2,
                height: 2
            });
        });

        document.getElementById("btn-preset-t2").addEventListener("click", async () => {
            document.getElementById("query-shape-id").value = "R01";
            await requestApi("/api/shapes/find", "GET", { id: "R01" });
        });

        document.getElementById("btn-preset-t3").addEventListener("click", async () => {
            document.getElementById("query-shape-id").value = "R99";
            await requestApi("/api/shapes/delete", "POST", { id: "R99" });
        });

        document.getElementById("btn-preset-points").addEventListener("click", async () => {
            await requestApi("/api/points", "POST", { id: "P01", x: -4, y: 3 });
            await requestApi("/api/points", "POST", { id: "P02", x: 5, y: -3 });
        });

        // 10. 视口缩放与自动包围盒扩容开关
        const autoFitCheckbox = document.getElementById("toggle-autofit");
        autoFitCheckbox.addEventListener("change", () => {
            uiState.autoFitViewport = autoFitCheckbox.checked;
            if (!uiState.autoFitViewport) {
                uiState.manualViewportLimit = Number(uiState.canvasData.viewportLimit) || 10;
            }
            renderAll();
        });

        document.getElementById("btn-zoom-in").addEventListener("click", () => {
            uiState.manualViewportLimit = Math.max(2, getEffectiveViewportLimit() - 2);
            uiState.autoFitViewport = false;
            autoFitCheckbox.checked = false;
            renderAll();
        });

        document.getElementById("btn-zoom-out").addEventListener("click", () => {
            uiState.manualViewportLimit = Math.min(200, getEffectiveViewportLimit() + 2);
            uiState.autoFitViewport = false;
            autoFitCheckbox.checked = false;
            renderAll();
        });

        document.getElementById("btn-zoom-reset").addEventListener("click", () => {
            uiState.manualViewportLimit = 10;
            uiState.autoFitViewport = true;
            autoFitCheckbox.checked = true;
            renderAll();
        });

        // 11. 画布鼠标移动坐标回显与点击命中查询
        canvasEl.addEventListener("mousemove", (event) => {
            const rect = canvasEl.getBoundingClientRect();
            const px = event.clientX - rect.left;
            const py = event.clientY - rect.top;
            const metrics = computeCanvasMetrics(rect.width, rect.height);
            const world = screenToWorld(px, py, metrics);
            document.getElementById("cursor-coords").textContent =
                `鼠标坐标: (${world.x.toFixed(2)}, ${world.y.toFixed(2)})`;
        });

        canvasEl.addEventListener("click", handleCanvasClick);
        window.addEventListener("resize", () => renderCartesianCanvas());

        // 清空日志
        document.getElementById("btn-clear-log").addEventListener("click", () => {
            document.getElementById("operation-log").innerHTML = "";
        });
    }

    /**
     * 页面加载完成后绑定事件并拉取初始画布状态。
     */
    window.addEventListener("DOMContentLoaded", () => {
        bindEvents();
        requestApi("/api/state", "GET", {}, true);
    });
})();
