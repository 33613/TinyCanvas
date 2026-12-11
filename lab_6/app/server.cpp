#if __has_include("canvas.h")
#include "canvas.h"
#include "data/circle.h"
#include "data/point.h"
#include "data/point_shape.h"
#include "data/rectangle.h"
#include "data/triangle.h"
#include "shape.h"
#else
#include "../src/canvas.h"
#include "../src/data/circle.h"
#include "../src/data/point.h"
#include "../src/data/point_shape.h"
#include "../src/data/rectangle.h"
#include "../src/data/triangle.h"
#include "../src/shape.h"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/**
 * 操作系统相关的底层套接字适配层。
 * 核心数据结构（Canvas、Shape 及各派生图形）全部位于 src/ 中，与操作系统解耦；
 * 不同操作系统或后续 Lab 复用时，仅由此文件负责网络与系统通信。
 */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace {

/**
 * 初始化操作系统的网络子系统（Windows 下初始化 Winsock，POSIX 下直接返回 true）。
 * @return 初始化成功返回 true，失败返回 false。
 */
bool initializeSocketSystem() {
#ifdef _WIN32
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
    return true;
#endif
}

/**
 * 清理操作系统的网络子系统资源。
 */
void cleanupSocketSystem() {
#ifdef _WIN32
    WSACleanup();
#endif
}

/**
 * 关闭指定的套接字连接句柄。
 * @param socket 待关闭的套接字描述符。
 */
void closeSocketHandle(SocketHandle socket) {
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

/**
 * 表示解析后的 HTTP 请求报文。
 */
struct HttpRequest {
    std::string method;
    std::string path;
    std::string query;
    std::string body;
};

/**
 * 表示待发送给前端浏览器的 HTTP 响应报文。
 */
struct HttpResponse {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;
};

/**
 * 去除字符串首尾的空白字符，不修改原字符串。
 * @param text 待处理的原始字符串。
 * @return 去除首尾空白后的新字符串。
 */
std::string trimString(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string::npos) {
        return "";
    }
    const std::size_t last = text.find_last_not_of(" \t\n\r\f\v");
    return text.substr(first, last - first + 1);
}

/**
 * 对字符串进行 JSON 转义，确保输出的 JSON 报文合法。
 * @param text 原始字符串。
 * @return 转义后的 JSON 文本（不含外层双引号）。
 */
std::string escapeJson(const std::string& text) {
    std::ostringstream out;
    for (unsigned char c : text) {
        switch (c) {
            case '\"':
                out << "\\\"";
                break;
            case '\\':
                out << "\\\\";
                break;
            case '\b':
                out << "\\b";
                break;
            case '\f':
                out << "\\f";
                break;
            case '\n':
                out << "\\n";
                break;
            case '\r':
                out << "\\r";
                break;
            case '\t':
                out << "\\t";
                break;
            default:
                if (c < 0x20) {
                    out << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c) << std::dec;
                } else {
                    out << static_cast<char>(c);
                }
                break;
        }
    }
    return out.str();
}

/**
 * 将 URL 编码（Percent-encoding 与 '+'）解码为原始字符串。
 * @param encoded URL 编码字符串。
 * @return 解码后的字符串。
 */
std::string urlDecode(const std::string& encoded) {
    std::string decoded;
    decoded.reserve(encoded.size());
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '+') {
            decoded.push_back(' ');
        } else if (encoded[i] == '%' && i + 2 < encoded.size()
                   && std::isxdigit(static_cast<unsigned char>(encoded[i + 1]))
                   && std::isxdigit(static_cast<unsigned char>(encoded[i + 2]))) {
            const std::string hex = encoded.substr(i + 1, 2);
            const char ch = static_cast<char>(std::strtol(hex.c_str(), nullptr, 16));
            decoded.push_back(ch);
            i += 2;
        } else {
            decoded.push_back(encoded[i]);
        }
    }
    return decoded;
}

/**
 * 解析形如 "k1=v1&k2=v2" 的 URL 查询字符串或表单请求体。
 * @param raw 原始键值对文本。
 * @return 参数名到参数值的映射表。
 */
std::map<std::string, std::string> parseKeyValueBody(const std::string& raw) {
    std::map<std::string, std::string> params;
    std::size_t start = 0;
    while (start <= raw.size()) {
        const std::size_t amp = raw.find('&', start);
        const std::string pair = (amp == std::string::npos)
            ? raw.substr(start)
            : raw.substr(start, amp - start);
        if (!pair.empty()) {
            const std::size_t eq = pair.find('=');
            if (eq == std::string::npos) {
                params[urlDecode(pair)] = "";
            } else {
                params[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
            }
        }
        if (amp == std::string::npos) {
            break;
        }
        start = amp + 1;
    }
    return params;
}

/**
 * 解析扁平 JSON 对象或 URL 编码表单为统一的键值映射表。
 * @param raw 原始请求体文本。
 * @return 解析后的参数映射表。
 */
std::map<std::string, std::string> parseRequestParams(const std::string& raw) {
    const std::string trimmed = trimString(raw);
    if (trimmed.empty()) {
        return {};
    }
    if (trimmed.front() != '{') {
        return parseKeyValueBody(trimmed);
    }

    std::map<std::string, std::string> params;
    std::size_t i = 1;
    while (i < trimmed.size()) {
        while (i < trimmed.size()
               && (std::isspace(static_cast<unsigned char>(trimmed[i]))
                   || trimmed[i] == ',' || trimmed[i] == '}')) {
            ++i;
        }
        if (i >= trimmed.size() || trimmed[i] != '\"') {
            break;
        }
        ++i;
        std::string key;
        while (i < trimmed.size() && trimmed[i] != '\"') {
            if (trimmed[i] == '\\' && i + 1 < trimmed.size()) {
                ++i;
            }
            key.push_back(trimmed[i++]);
        }
        if (i < trimmed.size() && trimmed[i] == '\"') {
            ++i;
        }
        while (i < trimmed.size()
               && (std::isspace(static_cast<unsigned char>(trimmed[i]))
                   || trimmed[i] == ':')) {
            ++i;
        }
        std::string value;
        if (i < trimmed.size() && trimmed[i] == '\"') {
            ++i;
            while (i < trimmed.size() && trimmed[i] != '\"') {
                if (trimmed[i] == '\\' && i + 1 < trimmed.size()) {
                    ++i;
                }
                value.push_back(trimmed[i++]);
            }
            if (i < trimmed.size() && trimmed[i] == '\"') {
                ++i;
            }
        } else {
            const std::size_t valStart = i;
            while (i < trimmed.size() && trimmed[i] != ',' && trimmed[i] != '}') {
                ++i;
            }
            value = trimString(trimmed.substr(valStart, i - valStart));
        }
        params[key] = value;
    }
    return params;
}

/**
 * 合并 URL 查询参数与请求体参数，请求体中的同名键优先。
 * @param request HTTP 请求对象。
 * @return 合并后的键值映射表。
 */
std::map<std::string, std::string> collectParams(const HttpRequest& request) {
    std::map<std::string, std::string> params = parseKeyValueBody(request.query);
    const std::map<std::string, std::string> bodyParams = parseRequestParams(request.body);
    for (const auto& entry : bodyParams) {
        params[entry.first] = entry.second;
    }
    return params;
}

/**
 * 从参数映射表中读取并严格解析一个有限浮点数。
 * @param params 参数映射表。
 * @param key 参数名。
 * @param value 接收解析结果的双精度浮点数引用。
 * @return 参数存在且为有限数值时返回 true，否则返回 false。
 */
bool readFiniteParam(const std::map<std::string, std::string>& params,
                     const std::string& key, double& value) {
    const auto it = params.find(key);
    if (it == params.end()) {
        return false;
    }
    const std::string trimmed = trimString(it->second);
    if (trimmed.empty()) {
        return false;
    }
    std::istringstream parser(trimmed);
    double parsed = 0.0;
    std::string extra;
    if (!(parser >> parsed) || (parser >> extra) || !std::isfinite(parsed)) {
        return false;
    }
    value = parsed;
    return true;
}

/**
 * 调用 Shape::show(std::ostream&) 获取图形的标准多态文本描述。
 * @param shape 图形基类只读引用。
 * @return 该图形通过 show() 输出的完整文本。
 */
std::string getShapeShowText(const Shape& shape) {
    std::ostringstream out;
    shape.show(out);
    return out.str();
}

/**
 * 将任意 Shape 派生对象序列化为统一结构的 JSON 对象字符串。
 * 公共字段（id、type、position、area、perimeter、showText）均通过 Shape 基类接口读取；
 * 几何专有绘制参数按具体派生类型补充，便于前端画布精确渲染和后续 Lab 扩展。
 * @param shape 图形基类只读引用。
 * @return 表示该图形完整信息的 JSON 字符串。
 */
std::string shapeToJson(const Shape& shape) {
    const Point pos = shape.getPosition();
    const std::string type = shape.getType();

    std::ostringstream out;
    out << std::fixed << std::setprecision(4);
    out << "{"
        << "\"id\":\"" << escapeJson(shape.getId()) << "\","
        << "\"type\":\"" << escapeJson(type) << "\","
        << "\"x\":" << pos.getX() << ","
        << "\"y\":" << pos.getY() << ","
        << "\"area\":" << shape.getArea() << ","
        << "\"perimeter\":" << shape.getPerimeter() << ","
        << "\"showText\":\"" << escapeJson(getShapeShowText(shape)) << "\"";

    if (const auto* rect = dynamic_cast<const Rectangle*>(&shape)) {
        out << ",\"width\":" << rect->getWidth()
            << ",\"height\":" << rect->getHeight();
    } else if (const auto* circle = dynamic_cast<const Circle*>(&shape)) {
        out << ",\"radius\":" << circle->getRadius();
    } else if (const auto* triangle = dynamic_cast<const Triangle*>(&shape)) {
        const Point p1 = triangle->getFirst();
        const Point p2 = triangle->getSecond();
        const Point p3 = triangle->getThird();
        out << ",\"x1\":" << p1.getX() << ",\"y1\":" << p1.getY()
            << ",\"x2\":" << p2.getX() << ",\"y2\":" << p2.getY()
            << ",\"x3\":" << p3.getX() << ",\"y3\":" << p3.getY();
    }

    out << "}";
    return out.str();
}

/**
 * 根据请求参数构造对应的 Shape 派生对象（Rectangle、Circle、Triangle、PointShape）。
 * 所有几何合法性校验（如空编号、非正宽高、非正半径、共线顶点）均由 src/ 中的构造函数完成。
 * @param params 请求参数表，需包含 type、id 及对应图形的几何参数。
 * @return 构造成功的 std::unique_ptr<Shape>。
 * @throws std::invalid_argument 当类型未知、参数缺失或几何约束不满足时抛出。
 */
std::unique_ptr<Shape> buildShapeFromParams(
    const std::map<std::string, std::string>& params) {
    const std::string type = params.count("type") ? trimString(params.at("type")) : "";
    const std::string id = params.count("id") ? trimString(params.at("id")) : "";

    if (type == "rectangle") {
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        if (!readFiniteParam(params, "x", x) || !readFiniteParam(params, "y", y)
            || !readFiniteParam(params, "width", width)
            || !readFiniteParam(params, "height", height)) {
            throw std::invalid_argument("矩形的位置坐标、宽度和高度都必须是有限数值");
        }
        return std::make_unique<Rectangle>(id, Point(x, y), width, height);
    }

    if (type == "circle") {
        double x = 0.0;
        double y = 0.0;
        double radius = 0.0;
        if (!readFiniteParam(params, "x", x) || !readFiniteParam(params, "y", y)
            || !readFiniteParam(params, "radius", radius)) {
            throw std::invalid_argument("圆心坐标和半径都必须是有限数值");
        }
        return std::make_unique<Circle>(id, Point(x, y), radius);
    }

    if (type == "triangle") {
        double x1 = 0.0;
        double y1 = 0.0;
        double x2 = 0.0;
        double y2 = 0.0;
        double x3 = 0.0;
        double y3 = 0.0;
        if (!readFiniteParam(params, "x1", x1) || !readFiniteParam(params, "y1", y1)
            || !readFiniteParam(params, "x2", x2) || !readFiniteParam(params, "y2", y2)
            || !readFiniteParam(params, "x3", x3) || !readFiniteParam(params, "y3", y3)) {
            throw std::invalid_argument("三角形的三个顶点坐标都必须是有限数值");
        }
        return std::make_unique<Triangle>(
            id, Point(x1, y1), Point(x2, y2), Point(x3, y3));
    }

    if (type == "point") {
        double x = 0.0;
        double y = 0.0;
        if (!readFiniteParam(params, "x", x) || !readFiniteParam(params, "y", y)) {
            throw std::invalid_argument("点的横坐标和纵坐标都必须是有限数值");
        }
        return std::make_unique<PointShape>(id, Point(x, y));
    }

    throw std::invalid_argument("不支持的图形类型：" + (type.empty() ? "(空)" : type));
}

/**
 * 复制一个已有图形并通过 Shape 基类接口调用 setPosition(newPos)，
 * 用于演示和测试 Shape::setPosition 多态位置更新（包括三角形三顶点同步平移）。
 * @param existing 画布中已有的图形只读引用。
 * @param newPos 新的基础位置。
 * @return 更新基础位置后的新图形 unique_ptr。
 */
std::unique_ptr<Shape> cloneShapeWithNewPosition(const Shape& existing, Point newPos) {
    std::unique_ptr<Shape> copy;
    if (const auto* rect = dynamic_cast<const Rectangle*>(&existing)) {
        copy = std::make_unique<Rectangle>(*rect);
    } else if (const auto* circle = dynamic_cast<const Circle*>(&existing)) {
        copy = std::make_unique<Circle>(*circle);
    } else if (const auto* triangle = dynamic_cast<const Triangle*>(&existing)) {
        copy = std::make_unique<Triangle>(*triangle);
    } else if (const auto* pointShape = dynamic_cast<const PointShape*>(&existing)) {
        copy = std::make_unique<PointShape>(*pointShape);
    }
    if (copy) {
        copy->setPosition(newPos);
    }
    return copy;
}

/**
 * 根据设计文档 3.2 节计算当前画布内所有图形的视口半边长 L。
 * 初始显示区域为 [-10, 10] × [-10, 10]；当任意图形包围盒超出范围时自动扩容。
 * @param canvas 当前画布对象的常量引用。
 * @return 视口半边长 L（至少为 10.0）。
 */
double computeViewportLimit(const Canvas& canvas) {
    double maxCoord = 10.0;
    const auto allShapes = canvas.getShapes();

    auto expandByCoord = [&maxCoord](double x, double y) {
        maxCoord = std::max(maxCoord, std::ceil(std::abs(x) + 1.0));
        maxCoord = std::max(maxCoord, std::ceil(std::abs(y) + 1.0));
    };

    for (const Shape* shape : allShapes) {
        if (!shape) {
            continue;
        }
        const Point pos = shape->getPosition();
        expandByCoord(pos.getX(), pos.getY());

        if (const auto* rect = dynamic_cast<const Rectangle*>(shape)) {
            expandByCoord(pos.getX() + rect->getWidth(), pos.getY() + rect->getHeight());
        } else if (const auto* circle = dynamic_cast<const Circle*>(shape)) {
            const double r = circle->getRadius();
            expandByCoord(pos.getX() + r, pos.getY() + r);
            expandByCoord(pos.getX() - r, pos.getY() - r);
        } else if (const auto* triangle = dynamic_cast<const Triangle*>(shape)) {
            const Point p2 = triangle->getSecond();
            const Point p3 = triangle->getThird();
            expandByCoord(p2.getX(), p2.getY());
            expandByCoord(p3.getX(), p3.getY());
        }
    }
    return maxCoord;
}

// 该功能为 lab_6 实现。
/** 保存列表的类型、面积区间与排序条件，不修改图形数据。 */
struct ViewOptions {
    std::string filterType;
    bool areaEnabled = false;
    double minArea = 0;
    double maxArea = 100;
    bool sortArea = false;
};

/** 从 Canvas 查询并排序，类型和面积条件同时生效。 */
std::vector<const Shape*> selectShapes(const Canvas& canvas, const ViewOptions& view) {
    auto result = view.areaEnabled
        ? canvas.getShapesByArea(view.minArea, view.maxArea)
        : canvas.getShapes();
    result.erase(std::remove_if(result.begin(), result.end(),
        [&view](const Shape* shape) {
            return !view.filterType.empty() && shape->getType() != view.filterType;
        }), result.end());
    if (view.sortArea) {
        auto ordered = canvas.getShapesSortedByArea();
        ordered.erase(std::remove_if(ordered.begin(), ordered.end(),
            [&result](const Shape* shape) {
                return std::find(result.begin(), result.end(), shape) == result.end();
            }), ordered.end());
        return ordered;
    }
    std::sort(result.begin(), result.end(), [](const Shape* a, const Shape* b) {
        return a->getId() < b->getId();
    });
    return result;
}

/** 返回当前条件的无匹配提示，供网页和文本结果共同使用。 */
std::string emptyQueryMessage(const Canvas& canvas, const ViewOptions& view) {
    if (view.areaEnabled) return "没有符合当前类型与面积区间的图形";
    if (!view.filterType.empty()) return "没有该类型图形：" + view.filterType;
    return canvas.getShapeCount() == 0 ? "画布为空" : "没有匹配图形";
}

/**
 * 将画布汇总、查询条件与排序后的图形集合序列化为 JSON。
 * 文本结果逐个调用 Shape::show，与网页列表使用相同的查询及排序结果。
 * @param canvas 当前画布对象的常量引用。
 * @param view 类型、面积区间与排序条件。
 * @return 画布完整状态的 JSON 字符串。
 */
std::string canvasStateToJson(const Canvas& canvas, const ViewOptions& view = {}) {
    const std::string& filterType = view.filterType;
    const auto allShapes = canvas.getShapes();
    // 该功能为 lab_5 实现。
    const double totalArea = canvas.getTotalArea();
    double totalPerimeter = 0.0;
    std::size_t rectCount = 0;
    std::size_t circleCount = 0;
    std::size_t triangleCount = 0;
    std::size_t pointCount = 0;

    for (const Shape* shape : allShapes) {
        if (!shape) {
            continue;
        }
        totalPerimeter += shape->getPerimeter();
        const std::string t = shape->getType();
        if (t == "rectangle") {
            ++rectCount;
        } else if (t == "circle") {
            ++circleCount;
        } else if (t == "triangle") {
            ++triangleCount;
        } else if (t == "point") {
            ++pointCount;
        }
    }

    const auto filteredShapes = selectShapes(canvas, view);
    // 列表和文本输出使用同一批指针，避免面积排序后文本仍按原顺序显示。
    std::ostringstream showStream;
    showStream << "画布 " << canvas.getName() << " 数量=" << canvas.getShapeCount()
               << " 总面积=" << totalArea << '\n';
    if (filteredShapes.empty()) showStream << emptyQueryMessage(canvas, view) << '\n';
    for (const Shape* shape : filteredShapes) {
        shape->show(showStream);
        showStream << '\n';
    }

    std::ostringstream out;
    out << std::fixed << std::setprecision(4);
    out << "{"
        << "\"canvasName\":\"" << escapeJson(canvas.getName()) << "\","
        << "\"shapeCount\":" << canvas.getShapeCount() << ","
        << "\"filterType\":\"" << escapeJson(filterType) << "\","
        << "\"filteredCount\":" << filteredShapes.size() << ","
        << "\"areaEnabled\":" << (view.areaEnabled ? "true" : "false") << ","
        << "\"minArea\":" << view.minArea << ","
        << "\"maxArea\":" << view.maxArea << ","
        << "\"sortArea\":" << (view.sortArea ? "true" : "false") << ","
        << "\"emptyMessage\":\"" << escapeJson(emptyQueryMessage(canvas, view)) << "\","
        << "\"totalArea\":" << totalArea << ","
        << "\"totalPerimeter\":" << totalPerimeter << ","
        << "\"viewportLimit\":" << computeViewportLimit(canvas) << ","
        << "\"canvasShowText\":\"" << escapeJson(showStream.str()) << "\","
        << "\"typeCounts\":{"
        << "\"rectangle\":" << rectCount << ","
        << "\"circle\":" << circleCount << ","
        << "\"triangle\":" << triangleCount << ","
        << "\"point\":" << pointCount
        << "},"
        << "\"shapes\":[";

    for (std::size_t i = 0; i < filteredShapes.size(); ++i) {
        if (i > 0) {
            out << ",";
        }
        out << shapeToJson(*filteredShapes[i]);
    }
    out << "]}";
    return out.str();
}

/**
 * 构造统一格式的 API JSON 响应。
 * @param ok 操作是否成功。
 * @param message 面向用户的中文结果说明。
 * @param canvas 当前画布对象的常量引用。
 * @param view 当前查询与排序条件。
 * @param shapeJson 单个目标图形的 JSON 字符串（无目标图形时为 "null"）。
 * @param status HTTP 状态码，默认 200。
 * @return 组装完成的 HttpResponse。
 */
HttpResponse makeApiResponse(bool ok, const std::string& message,
                             const Canvas& canvas,
                             const ViewOptions& view = {},
                             const std::string& shapeJson = "null",
                             int status = 200) {
    std::ostringstream out;
    out << "{"
        << "\"ok\":" << (ok ? "true" : "false") << ","
        << "\"message\":\"" << escapeJson(message) << "\","
        << "\"shape\":" << (shapeJson.empty() ? "null" : shapeJson) << ","
        << "\"state\":" << canvasStateToJson(canvas, view)
        << "}";
    HttpResponse response;
    response.status = status;
    response.contentType = "application/json; charset=utf-8";
    response.body = out.str();
    return response;
}

/**
 * 处理所有 /api/ 路由请求，通过 Canvas 与 Shape 的统一多态接口执行操作。
 * @param request 解析后的 HTTP 请求。
 * @param canvas 服务持有的画布实例引用。
 * @param view 当前查询与排序条件引用。
 * @return 包含操作反馈与最新画布状态的 HTTP 响应。
 */
HttpResponse handleApiRequest(const HttpRequest& request,
                              Canvas& canvas,
                              ViewOptions& view) {
    const auto params = collectParams(request);

    // 该功能为 lab_6 实现：先校验完整查询条件，失败时保留上一次有效视图。
    if (request.method == "GET" && request.path == "/api/state") {
        ViewOptions candidate = view;
        try {
            if (params.count("filterType")) candidate.filterType = trimString(params.at("filterType"));
            if (params.count("order")) {
                const auto& order = params.at("order");
                if (order != "id" && order != "area") throw std::invalid_argument("不支持的排序方式");
                candidate.sortArea = order == "area";
            }
            if (params.count("areaEnabled")) {
                const auto& enabled = params.at("areaEnabled");
                if (enabled != "0" && enabled != "1") throw std::invalid_argument("面积查询开关非法");
                candidate.areaEnabled = enabled == "1";
                if (candidate.areaEnabled &&
                    (!readFiniteParam(params, "minArea", candidate.minArea) ||
                     !readFiniteParam(params, "maxArea", candidate.maxArea))) {
                    throw std::invalid_argument("请输入有限的面积上下界");
                }
            }
            const auto matches = selectShapes(canvas, candidate);
            view = candidate;
            if (matches.empty()) return makeApiResponse(false, emptyQueryMessage(canvas, view), canvas, view);
            std::ostringstream message;
            message << "查询到 " << matches.size() << " 个图形；"
                    << (view.sortArea ? "按面积升序显示。" : "按编号显示。")
                    << "图形参数保持不变。";
            return makeApiResponse(true, message.str(), canvas, view);
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(false, std::string("查询失败：") + error.what(), canvas, view);
        }
    }

    // 该功能为 lab_6 实现：计算和校验由用户编写的 Canvas 与 Shape 接口负责。
    if (request.method == "POST" &&
        (request.path == "/api/shapes/move" || request.path == "/api/shapes/scale")) {
        const bool moving = request.path == "/api/shapes/move";
        const std::string action = moving ? "移动" : "缩放";
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        const Shape* shape = canvas.findShape(id);
        if (!shape) return makeApiResponse(false, action + "失败：不存在图形编号 " + id, canvas, view);
        const std::string before = getShapeShowText(*shape);
        try {
            if (moving) {
                double dx = 0, dy = 0;
                if (!readFiniteParam(params, "dx", dx) || !readFiniteParam(params, "dy", dy))
                    throw std::invalid_argument("横向和纵向位移必须是有限数值");
                canvas.moveShape(id, dx, dy);
            } else {
                double factor = 0;
                if (!readFiniteParam(params, "factor", factor))
                    throw std::invalid_argument("缩放比例必须是有限正数");
                canvas.scaleShape(id, factor);
            }
            return makeApiResponse(true, action + "成功。\n" + action + "前：" + before
                + "\n" + action + "后：" + getShapeShowText(*shape), canvas, view, shapeToJson(*shape));
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(false, action + "失败：" + error.what() + "；原图形保持不变。",
                canvas, view, shapeToJson(*shape));
        }
    }

    // 2. 创建或重置新画布（POST /api/canvas）
    if (request.method == "POST" && request.path == "/api/canvas") {
        const std::string name = params.count("name") ? trimString(params.at("name")) : "";
        if (name.empty()) {
            return makeApiResponse(false, "创建画布失败：画布名称不能为空。", canvas, view);
        }
        canvas = Canvas(name);
        view = ViewOptions{};
        std::ostringstream msg;
        msg << "创建画布成功：画布名称=\"" << canvas.getName()
            << "\"，当前图形数量=" << canvas.getShapeCount() << "。";
        return makeApiResponse(true, msg.str(), canvas, view);
    }

    // 3. 统一创建并添加任意 Shape 派生图形（POST /api/shapes -> Canvas::addShape）
    if (request.method == "POST" && request.path == "/api/shapes") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (!id.empty() && canvas.findShape(id) != nullptr) {
            return makeApiResponse(
                false,
                "添加失败：编号 \"" + id + "\" 已存在于画布中，原图形保持不变。",
                canvas,
                view);
        }
        try {
            std::unique_ptr<Shape> shape = buildShapeFromParams(params);
            const std::string createdId = shape->getId();
            if (!canvas.addShape(std::move(shape))) {
                return makeApiResponse(
                    false,
                    "添加失败：编号 \"" + createdId + "\" 已存在或对象无效。",
                    canvas,
                    view);
            }
            const Shape* saved = canvas.findShape(createdId);
            std::ostringstream msg;
            msg << "添加成功：" << (saved ? getShapeShowText(*saved) : createdId)
                << "（当前画布图形总数=" << canvas.getShapeCount() << "）。";
            return makeApiResponse(
                true,
                msg.str(),
                canvas,
                view,
                saved ? shapeToJson(*saved) : "null");
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(
                false,
                std::string("添加失败：") + error.what() + "。",
                canvas,
                view);
        }
    }

    // 4. 统一修改图形参数或基础位置（POST /api/shapes/update -> Canvas::updateShape）
    if (request.method == "POST" && request.path == "/api/shapes/update") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (id.empty()) {
            return makeApiResponse(false, "修改失败：请输入要修改的图形编号。", canvas, view);
        }
        const Shape* existing = canvas.findShape(id);
        if (existing == nullptr) {
            return makeApiResponse(
                false,
                "修改失败：画布中不存在编号为 \"" + id + "\" 的图形，其他对象保持不变。",
                canvas,
                view);
        }

        const std::string mode = params.count("mode") ? trimString(params.at("mode")) : "full";
        try {
            std::unique_ptr<Shape> updatedShape;
            if (mode == "position") {
                double x = 0.0;
                double y = 0.0;
                if (!readFiniteParam(params, "x", x) || !readFiniteParam(params, "y", y)) {
                    throw std::invalid_argument("新的基础位置坐标必须是有限数值");
                }
                updatedShape = cloneShapeWithNewPosition(*existing, Point(x, y));
            } else {
                std::map<std::string, std::string> fullParams = params;
                if (!fullParams.count("type") || trimString(fullParams["type"]).empty()) {
                    fullParams["type"] = existing->getType();
                }
                updatedShape = buildShapeFromParams(fullParams);
            }

            if (!canvas.updateShape(std::move(updatedShape))) {
                return makeApiResponse(
                    false, "修改失败：未能替换目标图形。", canvas, view);
            }
            const Shape* saved = canvas.findShape(id);
            std::ostringstream msg;
            msg << "修改成功：" << (saved ? getShapeShowText(*saved) : id) << "。";
            return makeApiResponse(
                true,
                msg.str(),
                canvas,
                view,
                saved ? shapeToJson(*saved) : "null");
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(
                false,
                std::string("修改失败：") + error.what() + "；原图形保持不变（"
                    + getShapeShowText(*existing) + "）。",
                canvas,
                view,
                shapeToJson(*existing));
        }
    }

    // 5. 统一按编号查找任意类型图形（GET /api/shapes/find?id=... -> Canvas::findShape）
    if (request.method == "GET" && request.path == "/api/shapes/find") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (id.empty()) {
            return makeApiResponse(false, "查找失败：请输入要查找的图形编号。", canvas, view);
        }
        const Shape* found = canvas.findShape(id);
        if (found == nullptr) {
            return makeApiResponse(
                false,
                "查找失败：画布中不存在编号为 \"" + id + "\" 的图形。",
                canvas,
                view);
        }
        std::ostringstream msg;
        msg << "查找成功：" << getShapeShowText(*found) << "。";
        return makeApiResponse(true, msg.str(), canvas, view, shapeToJson(*found));
    }

    // 6. 统一按编号删除任意类型图形（POST /api/shapes/delete -> Canvas::removeShape）
    if (request.method == "POST" && request.path == "/api/shapes/delete") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (id.empty()) {
            return makeApiResponse(false, "删除失败：请输入要删除的图形编号。", canvas, view);
        }
        if (!canvas.removeShape(id)) {
            std::ostringstream msg;
            msg << "删除失败：画布中不存在编号为 \"" << id
                << "\" 的图形，画布当前图形数量仍为 " << canvas.getShapeCount() << "。";
            return makeApiResponse(false, msg.str(), canvas, view);
        }
        std::ostringstream msg;
        msg << "删除成功：已移除图形 \"" << id
            << "\"，画布当前图形数量=" << canvas.getShapeCount() << "。";
        return makeApiResponse(true, msg.str(), canvas, view);
    }

    return makeApiResponse(
        false, "未找到对应的 API 接口：" + request.path, canvas, view, "null", 404);
}

/**
 * 根据文件扩展名返回对应的 HTTP MIME 类型。
 * @param path 静态文件路径。
 * @return Content-Type 响应头字符串。
 */
std::string detectMimeType(const std::filesystem::path& path) {
    const std::string ext = path.extension().string();
    if (ext == ".html") {
        return "text/html; charset=utf-8";
    }
    if (ext == ".css") {
        return "text/css; charset=utf-8";
    }
    if (ext == ".js") {
        return "application/javascript; charset=utf-8";
    }
    if (ext == ".svg") {
        return "image/svg+xml";
    }
    if (ext == ".json") {
        return "application/json; charset=utf-8";
    }
    return "text/plain; charset=utf-8";
}

/**
 * 自动定位与当前 server.cpp 同级的 ../web 前端目录。
 * 采用相对 __FILE__ 优先策略，后续 Lab 直接复制 app/ 与 web/ 即可无缝复用。
 * @return 定位到的 web 静态资源目录路径。
 */
// 该功能为 lab_5 实现：资源回退路径指向本实验。
std::filesystem::path locateWebDirectory() {
    const std::filesystem::path sourceDir =
        std::filesystem::path(__FILE__).parent_path();
    const std::vector<std::filesystem::path> candidates = {
        sourceDir / "../web",
        std::filesystem::current_path() / "lab_6/web",
        std::filesystem::current_path() / "web",
        std::filesystem::current_path() / "../lab_6/web"
    };
    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(candidate / "index.html", ec)) {
            return std::filesystem::canonical(candidate, ec);
        }
    }
    return sourceDir / "../web";
}

/**
 * 读取并返回 web 目录下的静态文件。
 * @param webDir 前端静态资源根目录。
 * @param requestPath 请求 URL 路径。
 * @return 包含静态文件内容的 HttpResponse。
 */
HttpResponse serveStaticFile(const std::filesystem::path& webDir,
                             const std::string& requestPath) {
    std::string relative = (requestPath == "/" || requestPath.empty())
        ? "index.html"
        : requestPath.substr(1);
    if (relative.find("..") != std::string::npos) {
        HttpResponse forbidden;
        forbidden.status = 403;
        forbidden.contentType = "text/plain; charset=utf-8";
        forbidden.body = "403 Forbidden";
        return forbidden;
    }

    const std::filesystem::path fullPath = webDir / relative;
    std::ifstream file(fullPath, std::ios::binary);
    if (!file) {
        HttpResponse notFound;
        notFound.status = 404;
        notFound.contentType = "text/plain; charset=utf-8";
        notFound.body = "404 Not Found: " + requestPath;
        return notFound;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();

    HttpResponse response;
    response.status = 200;
    response.contentType = detectMimeType(fullPath);
    response.body = buffer.str();
    return response;
}

/**
 * 从客户端套接字读取并解析完整的 HTTP 请求。
 * @param clientSocket 客户端连接套接字。
 * @param request 接收解析结果的 HttpRequest 引用。
 * @return 解析成功返回 true，连接断开或格式错误返回 false。
 */
bool readHttpRequest(SocketHandle clientSocket, HttpRequest& request) {
    std::string raw;
    char buffer[4096];
    std::size_t headerEnd = std::string::npos;
    std::size_t contentLength = 0;

    while (headerEnd == std::string::npos) {
        const auto bytesRead = recv(clientSocket, buffer, sizeof(buffer), 0);
        if (bytesRead <= 0) {
            return false;
        }
        raw.append(buffer, static_cast<std::size_t>(bytesRead));
        headerEnd = raw.find("\r\n\r\n");
        if (raw.size() > 65536) {
            return false;
        }
    }

    const std::string headerPart = raw.substr(0, headerEnd);
    std::istringstream headerStream(headerPart);
    std::string requestLine;
    if (!std::getline(headerStream, requestLine)) {
        return false;
    }
    if (!requestLine.empty() && requestLine.back() == '\r') {
        requestLine.pop_back();
    }

    std::istringstream lineStream(requestLine);
    std::string target;
    if (!(lineStream >> request.method >> target)) {
        return false;
    }

    const std::size_t qPos = target.find('?');
    if (qPos == std::string::npos) {
        request.path = target;
        request.query = "";
    } else {
        request.path = target.substr(0, qPos);
        request.query = target.substr(qPos + 1);
    }

    std::string headerLine;
    while (std::getline(headerStream, headerLine)) {
        if (!headerLine.empty() && headerLine.back() == '\r') {
            headerLine.pop_back();
        }
        const std::size_t colon = headerLine.find(':');
        if (colon != std::string::npos) {
            std::string key = headerLine.substr(0, colon);
            for (char& c : key) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (key == "content-length") {
                const std::string val = trimString(headerLine.substr(colon + 1));
                contentLength = static_cast<std::size_t>(std::strtoul(val.c_str(), nullptr, 10));
            }
        }
    }

    const std::size_t bodyStart = headerEnd + 4;
    while (raw.size() < bodyStart + contentLength) {
        const auto bytesRead = recv(clientSocket, buffer, sizeof(buffer), 0);
        if (bytesRead <= 0) {
            break;
        }
        raw.append(buffer, static_cast<std::size_t>(bytesRead));
    }

    request.body = raw.substr(bodyStart, contentLength);
    return true;
}

/**
 * 将 HttpResponse 组装为 HTTP/1.1 响应报文并写回客户端套接字。
 * @param clientSocket 客户端连接套接字。
 * @param response 待发送的 HTTP 响应对象。
 */
void sendHttpResponse(SocketHandle clientSocket, const HttpResponse& response) {
    std::string statusText = "OK";
    if (response.status == 400) {
        statusText = "Bad Request";
    } else if (response.status == 403) {
        statusText = "Forbidden";
    } else if (response.status == 404) {
        statusText = "Not Found";
    } else if (response.status >= 500) {
        statusText = "Internal Server Error";
    }

    std::ostringstream raw;
    raw << "HTTP/1.1 " << response.status << " " << statusText << "\r\n"
        << "Content-Type: " << response.contentType << "\r\n"
        << "Content-Length: " << response.body.size() << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Connection: close\r\n\r\n"
        << response.body;

    const std::string payload = raw.str();
    std::size_t totalSent = 0;
    while (totalSent < payload.size()) {
        const auto sent = send(
            clientSocket,
            payload.data() + totalSent,
            static_cast<int>(payload.size() - totalSent),
            0);
        if (sent <= 0) {
            break;
        }
        totalSent += static_cast<std::size_t>(sent);
    }
}

}  // namespace

/**
 * 启动基于 Shape 统一继承体系的 TinyCanvas 本地 Web 服务。
 * 支持命令行参数指定端口号（默认 8080）。
 * @param argc 命令行参数数量。
 * @param argv 命令行参数数组。
 * @return 正常退出返回 0，启动失败返回非 0。
 */
int main(int argc, char* argv[]) {
    int port = 8080;
    if (argc >= 2) {
        const int parsedPort = std::atoi(argv[1]);
        if (parsedPort > 0 && parsedPort <= 65535) {
            port = parsedPort;
        }
    }

    if (!initializeSocketSystem()) {
        std::cerr << "错误：无法初始化系统网络套接字服务。\n";
        return 1;
    }

    const SocketHandle serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == kInvalidSocket) {
        std::cerr << "错误：创建监听套接字失败。\n";
        cleanupSocketSystem();
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        std::cerr << "错误：无法绑定端口 " << port
                  << "，请检查端口是否被占用或传入其他端口号（如 ./lab6_server 8081）。\n";
        closeSocketHandle(serverSocket);
        cleanupSocketSystem();
        return 1;
    }

    if (listen(serverSocket, 16) < 0) {
        std::cerr << "错误：监听端口失败。\n";
        closeSocketHandle(serverSocket);
        cleanupSocketSystem();
        return 1;
    }

    // 该功能为 lab_5 实现。
    Canvas canvas("TinyCanvas-Lab06");
    ViewOptions view;
    const std::filesystem::path webDir = locateWebDirectory();

    std::cout << "========================================================\n"
              << "  TinyCanvas 统一 Shape 接口中间服务已启动\n"
              << "  当前画布: " << canvas.getName() << "\n"
              << "  前端目录: " << webDir.string() << "\n"
              << "  访问地址: http://127.0.0.1:" << port << "\n"
              << "========================================================\n"
              << std::flush;

    while (true) {
        sockaddr_in clientAddr{};
#ifdef _WIN32
        int clientLen = sizeof(clientAddr);
#else
        socklen_t clientLen = sizeof(clientAddr);
#endif
        const SocketHandle clientSocket = accept(
            serverSocket, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSocket == kInvalidSocket) {
            continue;
        }

        HttpRequest request;
        if (readHttpRequest(clientSocket, request)) {
            HttpResponse response;
            if (request.path.rfind("/api/", 0) == 0) {
                response = handleApiRequest(request, canvas, view);
            } else {
                response = serveStaticFile(webDir, request.path);
            }
            sendHttpResponse(clientSocket, response);
        }
        closeSocketHandle(clientSocket);
    }

    closeSocketHandle(serverSocket);
    cleanupSocketSystem();
    return 0;
}
