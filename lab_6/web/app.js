/**
 * TinyCanvas 统一 Shape 继承体系前端交互与可视化脚本。
 * 采用配置驱动（SHAPE_SCHEMAS）架构：
 * 1. 所有图形的创建、更新、查询、删除、按类型分类过滤均通过统一的 /api/shapes 接口完成；
 * 2. 后续 Lab（Lab05–Lab08）扩展新图形属性或移动、缩放、排序、文件持久化时，
 *    只需在 SHAPE_SCHEMAS 或工具栏上扩展，无需重写底层渲染和表单逻辑。
 */

(() => {
    "use strict";

    /**
     * 图形类型元数据注册表（Schema Registry）。
     * 统一定义 Circle、Rectangle、Triangle、PointShape 的表单字段、默认编号与渲染配色。
     */
    const SHAPE_SCHEMAS = {
        circle: {
            label: "圆形 (Circle)",
            defaultId: "C01",
            strokeColor: "#7c3aed",
            fillColor: "rgba(124, 58, 237, 0.16)",
            anchorLabel: "圆心 getPosition()",
            rows: [
                [
                    { key: "x", label: "圆心横坐标 x", defaultValue: 2 },
                    { key: "y", label: "圆心纵坐标 y", defaultValue: 1 }
                ],
                [
                    { key: "radius", label: "半径 radius (>0)", defaultValue: 2 }
                ]
            ]
        },
        rectangle: {
            label: "矩形 (Rectangle)",
            defaultId: "R01",
            strokeColor: "#2563eb",
            fillColor: "rgba(37, 99, 235, 0.16)",
            anchorLabel: "左下角 getPosition()",
            rows: [
                [
                    { key: "x", label: "左下角横坐标 x", defaultValue: 0 },
                    { key: "y", label: "左下角纵坐标 y", defaultValue: 0 }
                ],
                [
                    { key: "width", label: "宽度 width (>0)", defaultValue: 4 },
                    { key: "height", label: "高度 height (>0)", defaultValue: 3 }
                ]
            ]
        },
        triangle: {
            label: "三角形 (Triangle)",
            defaultId: "T01",
            strokeColor: "#059669",
            fillColor: "rgba(5, 150, 105, 0.18)",
            anchorLabel: "顶点1 getPosition()",
            rows: [
                [
                    { key: "x1", label: "顶点1 横坐标 x1", defaultValue: 0 },
                    { key: "y1", label: "顶点1 纵坐标 y1", defaultValue: 0 }
                ],
                [
                    { key: "x2", label: "顶点2 横坐标 x2", defaultValue: 3 },
                    { key: "y2", label: "顶点2 纵坐标 y2", defaultValue: 0 }
                ],
                [
                    { key: "x3", label: "顶点3 横坐标 x3", defaultValue: 0 },
                    { key: "y3", label: "顶点3 纵坐标 y3", defaultValue: 4 }
                ]
            ]
        },
        point: {
            label: "独立点 (PointShape)",
            defaultId: "P01",
            strokeColor: "#0f766e",
            fillColor: "rgba(15, 118, 110, 0.25)",
            anchorLabel: "坐标 getPosition()",
            rows: [
                [
                    { key: "x", label: "横坐标 x", defaultValue: -3 },
                    { key: "y", label: "纵坐标 y", defaultValue: 4 }
                ]
            ]
        }
    };

    /**
     * 前端视图状态，保存后端返回的最新 Canvas 快照与当前交互状态。
     */
    const uiState = {
        currentFormType: "circle",
        filterType: "",
        areaEnabled: false,
        minArea: "0",
        maxArea: "100",
        sortArea: false,
        selectedId: null,
        selectedShape: null,
        autoFitViewport: true,
        manualViewportLimit: 10,
        canvasData: {
            // 该功能为 lab_5 实现。
            canvasName: "TinyCanvas-Lab06",
            shapeCount: 0,
            filterType: "",
            filteredCount: 0,
            totalArea: 0,
            totalPerimeter: 0,
            viewportLimit: 10,
            canvasShowText: "画布 TinyCanvas-Lab06 数量=0 总面积=0\n画布为空",
            typeCounts: { rectangle: 0, circle: 0, triangle: 0, point: 0 },
            shapes: []
        }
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
     * 对字符串进行 HTML 转义，防止 DOM 注入。
     * @param {string} text 原始文本。
     * @return {string} 转义后的安全 HTML 字符串。
     */
    function escapeHtml(text) {
        const div = document.createElement("div");
        div.textContent = String(text ?? "");
        return div.innerHTML;
    }

    /**
     * 根据当前选中的图形类型 Schema 动态生成几何参数输入表单。
     * @param {string} type 图形类型标识（"circle" | "rectangle" | "triangle" | "point"）。
     * @param {Object} [prefillValues] 可选的预填充字段值对象。
     */
    function renderDynamicShapeFields(type, prefillValues = null) {
        const schema = SHAPE_SCHEMAS[type] || SHAPE_SCHEMAS.circle;
        uiState.currentFormType = type;

        document.querySelectorAll("#shape-type-tabs .type-tab").forEach((btn) => {
            btn.classList.toggle("active", btn.getAttribute("data-type") === type);
        });

        const idInput = document.getElementById("shape-id");
        if (prefillValues && prefillValues.id) {
            idInput.value = prefillValues.id;
        } else if (!prefillValues) {
            idInput.value = schema.defaultId;
        }

        const container = document.getElementById("dynamic-shape-fields");
        container.innerHTML = schema.rows
            .map((row) => {
                const gridClass = row.length === 2 ? "form-grid-2" : "form-stack";
                const fieldsHtml = row
                    .map((field) => {
                        const val =
                            prefillValues && prefillValues[field.key] !== undefined
                                ? formatNum(prefillValues[field.key])
                                : field.defaultValue;
                        return `
                            <div class="form-row">
                                <label for="field-${field.key}">${escapeHtml(field.label)}</label>
                                <input id="field-${field.key}" data-param="${field.key}"
                                       type="number" step="any" value="${escapeHtml(val)}" required>
                            </div>
                        `;
                    })
                    .join("");
                return `<div class="${gridClass}">${fieldsHtml}</div>`;
            })
            .join("");
    }

    /**
     * 收集当前图形表单中的 type、id 及所有动态几何参数。
     * @return {Object<string, string>} 可直接提交给 /api/shapes 的参数对象。
     */
    function collectShapeFormParams() {
        const params = {
            type: uiState.currentFormType,
            id: document.getElementById("shape-id").value
        };
        document.querySelectorAll("#dynamic-shape-fields input[data-param]").forEach((input) => {
            params[input.getAttribute("data-param")] = input.value;
        });
        return params;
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
        badge.textContent = ok ? "操作成功" : "提示 / 拦截";
        msgEl.textContent = message;

        const logList = document.getElementById("operation-log");
        const item = document.createElement("div");
        item.className = "log-entry " + (ok ? "ok" : "err");

        const timeStr = new Date().toTimeString().slice(0, 8);
        item.innerHTML =
            `<span class="log-time">[${escapeHtml(timeStr)}]</span>` +
            `<span>${escapeHtml(message)}</span>`;
        logList.prepend(item);
    }

    /**
     * 向后端 C++ 服务发送 HTTP 请求，并统一更新前端画布状态与日志。
     * @param {string} path API 路径。
     * @param {string} method HTTP 方法（"GET" 或 "POST"）。
     * @param {Object<string, string|number>} [params] 请求参数对象。
     * @param {boolean} [silentLog=false] 是否静默同步。
     * @return {Promise<Object|null>} 后端返回的响应 JSON。
     */
    async function requestApi(path, method = "GET", params = {}, silentLog = false) {
        try {
            let url = path;
            const options = { method, headers: {} };
            const payload = {
                filterType: uiState.filterType,
                areaEnabled: uiState.areaEnabled ? "1" : "0",
                minArea: uiState.minArea, maxArea: uiState.maxArea,
                order: uiState.sortArea ? "area" : "id",
                ...params
            };

            if (method === "GET") {
                const query = new URLSearchParams();
                Object.entries(payload).forEach(([k, v]) => {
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
                Object.entries(payload).forEach(([k, v]) => {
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
                // 该功能为 lab_6 实现：以服务端确认的条件为准，非法查询不会留在界面中。
                uiState.filterType = data.state.filterType;
                uiState.areaEnabled = data.state.areaEnabled;
                uiState.minArea = String(data.state.minArea);
                uiState.maxArea = String(data.state.maxArea);
                uiState.sortArea = data.state.sortArea;
            }
            if (data && data.shape) {
                uiState.selectedShape = data.shape;
                uiState.selectedId = data.shape.id;
                populateFormsFromShape(data.shape);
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

            if (["/api/shapes/move", "/api/shapes/scale"].includes(path) && data.message) {
                document.getElementById("transform-result").textContent = data.message;
            }
            renderAll();
            return data;
        } catch (error) {
            recordStatusAndLog(false, "无法连接本地 C++ 服务，请确认 server 已启动：" + error.message);
            return null;
        }
    }

    /**
     * 在画布状态刷新后同步更新当前已选中图形的最新参数；若已删除则清除选中。
     */
    function syncSelectedShapeFromState() {
        if (!uiState.selectedId) {
            uiState.selectedShape = null;
            return;
        }
        const match = uiState.canvasData.shapes.find((s) => s.id === uiState.selectedId);
        if (match) {
            uiState.selectedShape = match;
        } else {
            uiState.selectedId = null;
            uiState.selectedShape = null;
        }
    }

    /**
     * 将选中或查询到的图形数据自动回填到左侧的“创建/修改图形”、“基类位置更新”与“查询/删除”表单中。
     * @param {Object} shape 选中的图形数据对象。
     */
    function populateFormsFromShape(shape) {
        if (!shape) {
            return;
        }
        renderDynamicShapeFields(shape.type, shape);
        document.getElementById("query-shape-id").value = shape.id;
        document.getElementById("pos-shape-id").value = shape.id;
        document.getElementById("pos-x").value = formatNum(shape.x);
        document.getElementById("pos-y").value = formatNum(shape.y);
        document.getElementById("move-id").value = shape.id;
        document.getElementById("scale-id").value = shape.id;
    }

    /**
     * 计算当前生效的视口半边长 L。
     * @return {number} 视口半边长 L（自动扩容时至少为 10）。
     */
    function getEffectiveViewportLimit() {
        if (uiState.autoFitViewport) {
            return Math.max(10, Number(uiState.canvasData.viewportLimit) || 10);
        }
        return Math.max(2, uiState.manualViewportLimit);
    }

    /**
     * 将二维世界笛卡尔坐标 (x, y) 转换为 HTML5 Canvas 像素坐标 (px, py)。
     * @param {number} worldX 世界横坐标。
     * @param {number} worldY 世界纵坐标。
     * @param {Object} metrics 视口像素映射参数。
     * @return {{px: number, py: number}} 屏幕像素坐标。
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
     * @param {Object} metrics 视口像素映射参数。
     * @return {{x: number, y: number}} 世界笛卡尔坐标。
     */
    function screenToWorld(px, py, metrics) {
        return {
            x: (px - metrics.originX) / metrics.scale,
            y: (metrics.originY - py) / metrics.scale
        };
    }

    /**
     * 计算当前 Canvas 元素的中心原点像素位置与缩放比例。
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
     * 在二维笛卡尔坐标系画布上绘制单个 Shape 对象（支持 Circle、Rectangle、Triangle、PointShape）。
     * @param {Object} shape 图形 JSON 对象。
     * @param {Object} metrics 视口像素映射参数。
     */
    function drawShapeOnCanvas(shape, metrics) {
        const isSelected = uiState.selectedId === shape.id;
        const schema = SHAPE_SCHEMAS[shape.type] || SHAPE_SCHEMAS.circle;
        const strokeColor = isSelected ? "#d97706" : schema.strokeColor;
        const fillColor = isSelected ? "rgba(245, 158, 11, 0.25)" : schema.fillColor;

        ctx.save();
        ctx.strokeStyle = strokeColor;
        ctx.fillStyle = fillColor;
        ctx.lineWidth = isSelected ? 2.6 : 1.9;

        if (shape.type === "rectangle") {
            const bl = worldToScreen(shape.x, shape.y, metrics);
            const tr = worldToScreen(shape.x + shape.width, shape.y + shape.height, metrics);
            const rx = bl.px;
            const ry = tr.py;
            const rw = tr.px - bl.px;
            const rh = bl.py - tr.py;

            ctx.fillRect(rx, ry, rw, rh);
            ctx.strokeRect(rx, ry, rw, rh);

            // 左下角基础位置锚点
            ctx.fillStyle = strokeColor;
            ctx.beginPath();
            ctx.arc(bl.px, bl.py, 4, 0, Math.PI * 2);
            ctx.fill();

            drawShapeLabel(`${shape.id} (矩形)`, rx + 5, ry + 15, strokeColor);
        } else if (shape.type === "circle") {
            const center = worldToScreen(shape.x, shape.y, metrics);
            const pixelRadius = Math.max(2, shape.radius * metrics.scale);

            ctx.beginPath();
            ctx.arc(center.px, center.py, pixelRadius, 0, Math.PI * 2);
            ctx.fill();
            ctx.stroke();

            // 圆心基础位置锚点
            ctx.fillStyle = strokeColor;
            ctx.beginPath();
            ctx.arc(center.px, center.py, 3.8, 0, Math.PI * 2);
            ctx.fill();

            drawShapeLabel(
                `${shape.id} (r=${formatNum(shape.radius)})`,
                center.px + 6,
                center.py - 6,
                strokeColor
            );
        } else if (shape.type === "triangle") {
            const p1 = worldToScreen(shape.x1, shape.y1, metrics);
            const p2 = worldToScreen(shape.x2, shape.y2, metrics);
            const p3 = worldToScreen(shape.x3, shape.y3, metrics);

            ctx.beginPath();
            ctx.moveTo(p1.px, p1.py);
            ctx.lineTo(p2.px, p2.py);
            ctx.lineTo(p3.px, p3.py);
            ctx.closePath();
            ctx.fill();
            ctx.stroke();

            // 标记三个顶点，其中第一个顶点（基础位置）使用实心稍大圆点
            [p1, p2, p3].forEach((pt, idx) => {
                ctx.fillStyle = idx === 0 ? strokeColor : "#ffffff";
                ctx.beginPath();
                ctx.arc(pt.px, pt.py, idx === 0 ? 4.2 : 3.2, 0, Math.PI * 2);
                ctx.fill();
                ctx.stroke();
            });

            const cx = (p1.px + p2.px + p3.px) / 3;
            const cy = (p1.py + p2.py + p3.py) / 3;
            drawShapeLabel(`${shape.id} (三角形)`, cx - 22, cy, strokeColor);
        } else if (shape.type === "point") {
            const pt = worldToScreen(shape.x, shape.y, metrics);
            if (isSelected) {
                ctx.beginPath();
                ctx.arc(pt.px, pt.py, 10, 0, Math.PI * 2);
                ctx.stroke();
            }
            ctx.fillStyle = strokeColor;
            ctx.beginPath();
            ctx.arc(pt.px, pt.py, 5, 0, Math.PI * 2);
            ctx.fill();

            drawShapeLabel(
                `${shape.id} (${formatNum(shape.x)}, ${formatNum(shape.y)})`,
                pt.px + 8,
                pt.py - 6,
                strokeColor
            );
        }

        ctx.restore();
    }

    /**
     * 在画布指定像素位置绘制带半透明白底的图形文字标签。
     * @param {string} text 标签文本。
     * @param {number} px 屏幕横坐标。
     * @param {number} py 屏幕纵坐标。
     * @param {string} color 字体颜色。
     */
    function drawShapeLabel(text, px, py, color) {
        ctx.save();
        ctx.font = "bold 11.5px -apple-system, sans-serif";
        const w = ctx.measureText(text).width;
        ctx.fillStyle = "rgba(255, 255, 255, 0.88)";
        ctx.fillRect(px - 3, py - 11, w + 6, 15);
        ctx.fillStyle = color;
        ctx.fillText(text, px, py);
        ctx.restore();
    }

    /**
     * 渲染二维笛卡尔坐标系网格、坐标轴、初始视口参考框及当前过滤条件下的全部图形。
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

        let step = 1;
        if (limit > 50) {
            step = 10;
        } else if (limit > 25) {
            step = 5;
        } else if (limit > 12) {
            step = 2;
        }

        const topLeft = worldToScreen(-limit, limit, metrics);
        const bottomRight = worldToScreen(limit, -limit, metrics);
        const boxW = bottomRight.px - topLeft.px;
        const boxH = bottomRight.py - topLeft.py;

        ctx.fillStyle = "#ffffff";
        ctx.fillRect(topLeft.px, topLeft.py, boxW, boxH);

        // 网格线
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

        // 当视口自动扩容超过 10 时，标出设计文档初始 [-10, 10] 视口参考框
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

        ctx.strokeStyle = "#cbd5e1";
        ctx.lineWidth = 1.5;
        ctx.strokeRect(topLeft.px, topLeft.py, boxW, boxH);

        // X 轴与 Y 轴
        ctx.strokeStyle = "#334155";
        ctx.fillStyle = "#334155";
        ctx.lineWidth = 1.6;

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

        ctx.fillStyle = "#dc2626";
        ctx.beginPath();
        ctx.arc(metrics.originX, metrics.originY, 3.5, 0, Math.PI * 2);
        ctx.fill();

        // 依次绘制当前列表中的所有 Shape
        uiState.canvasData.shapes.forEach((shape) => {
            drawShapeOnCanvas(shape, metrics);
        });

        ctx.restore();
    }

    /**
     * 更新顶部指标栏的画布名称、总数量、各类型分布、总面积、总周长与视口范围。
     */
    function renderTopMetrics() {
        const state = uiState.canvasData;
        const counts = state.typeCounts || { rectangle: 0, circle: 0, triangle: 0, point: 0 };
        const limit = getEffectiveViewportLimit();

        document.getElementById("metric-canvas-name").textContent = state.canvasName;
        document.getElementById("metric-shape-count").textContent = String(state.shapeCount);
        document.getElementById("metric-type-breakdown").textContent =
            `${counts.rectangle || 0} / ${counts.circle || 0} / ${counts.triangle || 0} / ${counts.point || 0}`;
        document.getElementById("metric-total-area").textContent = formatNum(state.totalArea);
        document.getElementById("metric-total-perimeter").textContent = formatNum(state.totalPerimeter);
        document.getElementById("metric-viewport").textContent =
            `[-${formatNum(limit)}, ${formatNum(limit)}]²`;
    }

    /**
     * 渲染右侧“Shape 多态详情 (Inspector)”卡片，展示基类公共接口与派生类专有参数。
     */
    function renderInspector() {
        const box = document.getElementById("shape-inspector");
        const s = uiState.selectedShape;
        if (!s) {
            box.className = "inspector-box empty";
            box.textContent =
                "尚未选中或查询图形。可在左侧按编号查找，或在画布/列表中点击任意图形。";
            return;
        }

        const schema = SHAPE_SCHEMAS[s.type] || { label: s.type, anchorLabel: "位置 getPosition()" };
        let specificFieldHtml = "";
        if (s.type === "rectangle") {
            specificFieldHtml = `
                <div class="inspector-field">
                    <span>宽度 × 高度 (getWidth / getHeight)</span>
                    <strong>${formatNum(s.width)} × ${formatNum(s.height)}</strong>
                </div>
            `;
        } else if (s.type === "circle") {
            specificFieldHtml = `
                <div class="inspector-field">
                    <span>半径 (Circle::getRadius)</span>
                    <strong>${formatNum(s.radius)}</strong>
                </div>
            `;
        } else if (s.type === "triangle") {
            specificFieldHtml = `
                <div class="inspector-field full">
                    <span>三个顶点 (getFirst / getSecond / getThird)</span>
                    <strong>(${formatNum(s.x1)}, ${formatNum(s.y1)}), (${formatNum(s.x2)}, ${formatNum(s.y2)}), (${formatNum(s.x3)}, ${formatNum(s.y3)})</strong>
                </div>
            `;
        }

        box.className = "inspector-box";
        box.innerHTML = `
            <div><strong>${escapeHtml(schema.label)}</strong> — <code>Shape::getId() = "${escapeHtml(s.id)}"</code></div>
            <div class="inspector-grid">
                <div class="inspector-field">
                    <span>类型标识 getType()</span>
                    <strong>${escapeHtml(s.type)}</strong>
                </div>
                <div class="inspector-field">
                    <span>${escapeHtml(schema.anchorLabel)}</span>
                    <strong>(${formatNum(s.x)}, ${formatNum(s.y)})</strong>
                </div>
                ${specificFieldHtml}
                <div class="inspector-field">
                    <span>面积 getArea() const</span>
                    <strong>${formatNum(s.area)}</strong>
                </div>
                <div class="inspector-field">
                    <span>周长 getPerimeter() const</span>
                    <strong>${formatNum(s.perimeter)}</strong>
                </div>
                <div class="inspector-field full">
                    <span>多态流输出 Shape::show(std::ostream&amp;)</span>
                    <strong>${escapeHtml(s.showText)}</strong>
                </div>
            </div>
        `;
    }

    /**
     * 渲染右侧分类图形列表与 Canvas::show(output, type) 输出流预览框。
     */
    function renderShapeListAndStream() {
        const state = uiState.canvasData;
        document.getElementById("list-summary-tag").textContent =
            `当前显示 ${state.shapes.length} / 总计 ${state.shapeCount} 项`;

        document.querySelectorAll("#type-filter-bar .filter-chip").forEach((chip) => {
            chip.classList.toggle("active", chip.getAttribute("data-filter") === uiState.filterType);
        });

        const listContainer = document.getElementById("shape-list");
        if (state.shapes.length === 0) {
            const emptyMsg = state.emptyMessage || "画布为空";
            listContainer.innerHTML = `<p class="empty-hint">${escapeHtml(emptyMsg)}</p>`;
        } else {
            listContainer.innerHTML = state.shapes
                .map((s, index) => {
                    const selectedClass = uiState.selectedId === s.id ? "selected" : "";
                    return `
                        <div class="shape-item ${selectedClass}" data-id="${escapeHtml(s.id)}">
                            <div class="shape-item-top">
                                <div class="shape-id-group">
                                    <span class="shape-id-badge">${escapeHtml(s.id)}</span>
                                    <span class="shape-type-pill ${escapeHtml(s.type)}">${escapeHtml(s.type)}</span>
                                </div>
                                <div class="shape-item-actions">
                                    <button type="button" class="mini-btn" data-action="find" data-id="${escapeHtml(s.id)}">查找</button>
                                    <button type="button" class="mini-btn danger" data-action="delete" data-id="${escapeHtml(s.id)}">删除</button>
                                </div>
                            </div>
                            <div class="shape-item-meta">${index + 1}. ${escapeHtml(s.showText)}</div>
                        </div>
                    `;
                })
                .join("");
        }

        document.getElementById("canvas-show-output").textContent = state.canvasShowText || "";
        document.getElementById("query-type").value = uiState.filterType;
        document.getElementById("area-enabled").checked = uiState.areaEnabled;
        document.getElementById("area-min").value = uiState.minArea;
        document.getElementById("area-max").value = uiState.maxArea;
        document.getElementById("query-order").value = uiState.sortArea ? "area" : "id";
        document.getElementById("view-description").textContent =
            `${uiState.filterType || "全部类型"}，` +
            (uiState.areaEnabled ? `面积 [${uiState.minArea}, ${uiState.maxArea}]，` : "不限制面积，") +
            (uiState.sortArea ? "按面积升序显示" : "按编号显示");
    }

    /**
     * 统一刷新页面全部视图组件。
     */
    function renderAll() {
        renderTopMetrics();
        renderInspector();
        renderShapeListAndStream();
        renderCartesianCanvas();
    }

    /**
     * 判断世界坐标点 (wx, wy) 是否位于三角形 (x1,y1)-(x2,y2)-(x3,y3) 内部。
     * @param {number} wx 待检测点横坐标。
     * @param {number} wy 待检测点纵坐标。
     * @param {Object} tri 三角形对象。
     * @return {boolean} 在三角形内部或边界上时返回 true。
     */
    function isPointInTriangle(wx, wy, tri) {
        const sign = (ax, ay, bx, by, cx, cy) =>
            (ax - cx) * (by - cy) - (bx - cx) * (ay - cy);
        const d1 = sign(wx, wy, tri.x1, tri.y1, tri.x2, tri.y2);
        const d2 = sign(wx, wy, tri.x2, tri.y2, tri.x3, tri.y3);
        const d3 = sign(wx, wy, tri.x3, tri.y3, tri.x1, tri.y1);
        const hasNeg = d1 < 0 || d2 < 0 || d3 < 0;
        const hasPos = d1 > 0 || d2 > 0 || d3 > 0;
        return !(hasNeg && hasPos);
    }

    /**
     * 处理二维画布点击拾取：检测鼠标点击位置命中的点、圆、三角形或矩形，并调用 findShape。
     * @param {MouseEvent} event 鼠标点击事件。
     */
    function handleCanvasClick(event) {
        const rect = canvasEl.getBoundingClientRect();
        const px = event.clientX - rect.left;
        const py = event.clientY - rect.top;
        const metrics = computeCanvasMetrics(rect.width, rect.height);
        const world = screenToWorld(px, py, metrics);

        const shapes = uiState.canvasData.shapes;
        // 1. 优先检测独立点
        for (let i = shapes.length - 1; i >= 0; i -= 1) {
            const s = shapes[i];
            if (s.type === "point") {
                const sp = worldToScreen(s.x, s.y, metrics);
                if (Math.hypot(px - sp.px, py - sp.py) <= 9) {
                    requestApi("/api/shapes/find", "GET", { id: s.id });
                    return;
                }
            }
        }

        // 2. 检测圆、三角形、矩形
        for (let i = shapes.length - 1; i >= 0; i -= 1) {
            const s = shapes[i];
            if (s.type === "circle") {
                if (Math.hypot(world.x - s.x, world.y - s.y) <= s.radius) {
                    requestApi("/api/shapes/find", "GET", { id: s.id });
                    return;
                }
            } else if (s.type === "triangle") {
                if (isPointInTriangle(world.x, world.y, s)) {
                    requestApi("/api/shapes/find", "GET", { id: s.id });
                    return;
                }
            } else if (s.type === "rectangle") {
                if (
                    world.x >= s.x &&
                    world.x <= s.x + s.width &&
                    world.y >= s.y &&
                    world.y <= s.y + s.height
                ) {
                    requestApi("/api/shapes/find", "GET", { id: s.id });
                    return;
                }
            }
        }
    }

    /**
     * 绑定页面上的所有表单、分类筛选器、预设测试按钮与画布交互事件。
     */
    function bindEvents() {
        // 图形类型选项卡切换
        document.getElementById("shape-type-tabs").addEventListener("click", (event) => {
            const btn = event.target.closest(".type-tab[data-type]");
            if (btn) {
                renderDynamicShapeFields(btn.getAttribute("data-type"));
            }
        });

        // 该功能为 lab_6 实现。
        document.getElementById("form-move").addEventListener("submit", async (event) => {
            event.preventDefault();
            await requestApi("/api/shapes/move", "POST", {
                id: document.getElementById("move-id").value,
                dx: document.getElementById("move-dx").value,
                dy: document.getElementById("move-dy").value
            });
        });
        document.getElementById("form-scale").addEventListener("submit", async (event) => {
            event.preventDefault();
            await requestApi("/api/shapes/scale", "POST", {
                id: document.getElementById("scale-id").value,
                factor: document.getElementById("scale-factor").value
            });
        });
        document.getElementById("form-view").addEventListener("submit", async (event) => {
            event.preventDefault();
            uiState.filterType = document.getElementById("query-type").value.trim();
            uiState.areaEnabled = document.getElementById("area-enabled").checked;
            uiState.minArea = document.getElementById("area-min").value;
            uiState.maxArea = document.getElementById("area-max").value;
            uiState.sortArea = document.getElementById("query-order").value === "area";
            await requestApi("/api/state");
        });
        document.getElementById("btn-clear-view").addEventListener("click", async () => {
            await requestApi("/api/state", "GET", { filterType: "", areaEnabled: "0", order: "id" });
        });
        for (const number of [1, 2, 3]) {
            document.getElementById(`btn-lab6-t${number}`).addEventListener("click", async () => {
                const buttons = document.querySelectorAll(".lab6-demo");
                buttons.forEach((button) => { button.disabled = true; });
                try {
                    const created = await requestApi("/api/canvas", "POST", { name: `Lab06 T${number}` });
                    if (!created?.ok) return;
                    document.getElementById("transform-result").textContent = "执行后显示操作前后的实际参数。";
                    for (const params of [
                        { type: "rectangle", id: "R01", x: 0, y: 0, width: 4, height: 3 },
                        { type: "circle", id: "C01", x: 2, y: 1, radius: 2 },
                        { type: "triangle", id: "T01", x1: 0, y1: 0, x2: 3, y2: 0, x3: 0, y3: 4 }
                    ]) {
                        if (!(await requestApi("/api/shapes", "POST", params))?.ok) return;
                    }
                    if (number === 1) await requestApi("/api/shapes/move", "POST", { id: "R01", dx: 2, dy: -1 });
                    if (number === 2) await requestApi("/api/shapes/scale", "POST", { id: "R01", factor: 2 });
                    if (number === 3) await requestApi("/api/state", "GET", { order: "area" });
                } finally {
                    buttons.forEach((button) => { button.disabled = false; });
                }
            });
        }
        // 1. 创建新画布
        document.getElementById("form-canvas").addEventListener("submit", async (e) => {
            e.preventDefault();
            const name = document.getElementById("input-canvas-name").value;
            uiState.selectedId = null;
            uiState.selectedShape = null;
            uiState.filterType = "";
            await requestApi("/api/canvas", "POST", { name });
        });

        // 2. 统一添加图形 (Canvas::addShape)
        document.getElementById("form-shape").addEventListener("submit", async (e) => {
            e.preventDefault();
            const params = collectShapeFormParams();
            await requestApi("/api/shapes", "POST", params);
        });

        // 3. 统一替换修改图形参数 (Canvas::updateShape)
        document.getElementById("btn-update-shape").addEventListener("click", async () => {
            const params = { ...collectShapeFormParams(), mode: "full" };
            await requestApi("/api/shapes/update", "POST", params);
        });

        // 4. 通过 Shape 基类接口修改基础位置 (Shape::setPosition)
        document.getElementById("form-set-position").addEventListener("submit", async (e) => {
            e.preventDefault();
            await requestApi("/api/shapes/update", "POST", {
                id: document.getElementById("pos-shape-id").value,
                x: document.getElementById("pos-x").value,
                y: document.getElementById("pos-y").value,
                mode: "position"
            });
        });

        // 5. 按编号查找与删除图形
        document.getElementById("form-query-delete").addEventListener("submit", async (e) => {
            e.preventDefault();
            const id = document.getElementById("query-shape-id").value;
            await requestApi("/api/shapes/find", "GET", { id });
        });

        document.getElementById("btn-delete-shape").addEventListener("click", async () => {
            const id = document.getElementById("query-shape-id").value;
            await requestApi("/api/shapes/delete", "POST", { id });
        });

        // 6. 按类型分类过滤按钮组 (Canvas::getShapes(type))
        document.getElementById("type-filter-bar").addEventListener("click", async (event) => {
            const chip = event.target.closest(".filter-chip[data-filter]");
            if (!chip) {
                return;
            }
            uiState.filterType = chip.getAttribute("data-filter") || "";
            await requestApi("/api/state", "GET", {});
        });

        // 7. 图形列表项点击委托
        document.getElementById("shape-list").addEventListener("click", async (event) => {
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
                await requestApi("/api/shapes/find", "GET", { id: row.getAttribute("data-id") });
            }
        });

        // 该功能为 lab_5 实现：快捷栏准备 T1、T2、T3 的真实图形数据。
        document.getElementById("btn-preset-t1").addEventListener("click", async () => {
            await requestApi("/api/shapes", "POST", {
                type: "rectangle", id: "R01", x: 0, y: 0, width: 4, height: 3
            });
            await requestApi("/api/shapes/find", "GET", { id: "R01" });
        });

        document.getElementById("btn-preset-t2").addEventListener("click", async () => {
            await requestApi("/api/shapes", "POST", {
                type: "circle", id: "C01", x: 2, y: 1, radius: 2
            });
            await requestApi("/api/shapes/find", "GET", { id: "C01" });
        });

        document.getElementById("btn-preset-t3").addEventListener("click", async () => {
            await requestApi("/api/shapes", "POST", {
                type: "triangle", id: "T01", x1: 0, y1: 0, x2: 3, y2: 0, x3: 0, y3: 4
            });
            await requestApi("/api/shapes/find", "GET", { id: "T01" });
        });

        document.getElementById("btn-preset-point").addEventListener("click", async () => {
            await requestApi("/api/shapes", "POST", {
                type: "point",
                id: "P01",
                x: -4,
                y: 3
            });
        });

        // 9. 视口缩放控制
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

        // 10. 画布鼠标坐标与点击拾取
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

        document.getElementById("btn-clear-log").addEventListener("click", () => {
            document.getElementById("operation-log").innerHTML = "";
        });
    }

    /**
     * 页面加载完成后初始化动态表单、绑定交互事件并拉取初始画布状态。
     */
    window.addEventListener("DOMContentLoaded", () => {
        renderDynamicShapeFields("circle");
        bindEvents();
        requestApi("/api/state", "GET", {}, true);
    });
})();
