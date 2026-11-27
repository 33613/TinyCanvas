#if __has_include("canvas.h")
#include "canvas.h"
#else
#include "../src/canvas.h"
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
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/**
 * 操作系统相关的底层套接字头文件与类型适配层。
 * 核心数据结构（Canvas、Point、Rectangle）完全位于 src/ 中，与操作系统解耦；
 * 跨平台移植时仅需调整此处的系统套接字封装。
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
 * 初始化操作系统的网络子系统（Windows 下初始化 Winsock，POSIX 系统下为空操作）。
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
 * 关闭指定的套接字描述符。
 * @param socket 待关闭的套接字句柄。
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
 * 表示待发送给浏览器的 HTTP 响应报文。
 */
struct HttpResponse {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;
};

/**
 * 去除字符串首尾的空白字符，不修改原字符串。
 * @param text 待处理的字符串。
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
 * 对字符串进行 JSON 转义，确保拼装出的 JSON 字段合法且安全。
 * @param text 原始字符串。
 * @return 转义后的 JSON 字符串内容（不含外层双引号）。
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
 * 将浮点数格式化为简洁的字符串（去除末尾多余的零，避免科学计数法影响阅读）。
 * @param value 待格式化的有限浮点数。
 * @return 格式化后的数值文本。
 */
std::string formatNumber(double value) {
    if (!std::isfinite(value)) {
        return "0";
    }
    if (std::abs(value) < 1e-12) {
        value = 0.0;
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(4) << value;
    std::string result = out.str();
    while (result.size() > 1 && result.back() == '0') {
        result.pop_back();
    }
    if (!result.empty() && result.back() == '.') {
        result.pop_back();
    }
    return result;
}

/**
 * 将 URL 编码（Percent-encoding 及 '+' 号）的字符串解码为原始文本。
 * @param encoded URL 编码字符串。
 * @return 解码后的原始字符串。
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
 * 解析形如 "k1=v1&k2=v2" 的查询参数或表单请求体。
 * @param raw 待解析的键值对字符串。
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
 * 解析扁平 JSON 对象（如 {"id":"R01","x":0,"y":0}）为键值映射表。
 * 同时兼容前端发送 JSON 或 URL 编码表单。
 * @param raw 原始请求体字符串。
 * @return 解析出的参数映射表。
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
 * @return 合并后的参数映射表。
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
 * 将字符串严格解析为有限双精度浮点数，拒绝空白、非数字或多余字符。
 * @param text 待解析的字符串。
 * @param value 接收解析结果的引用。
 * @return 解析成功且为有限数值时返回 true，否则返回 false。
 */
bool parseFiniteDouble(const std::string& text, double& value) {
    const std::string trimmed = trimString(text);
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
 * 根据设计文档 3.2 节计算当前视口半边长 L。
 * 初始显示区域为 [-10, 10] × [-10, 10]；当图形超出范围时根据包围盒自动扩容。
 * 视口尺寸变化不修改任何图形坐标。
 * @param canvas 当前画布对象的常量引用。
 * @return 视口半边长 L（至少为 10.0）。
 */
double computeViewportLimit(const Canvas& canvas) {
    double maxCoord = 10.0;
    for (const auto& entry : canvas.getPoints()) {
        const Point& p = entry.second;
        maxCoord = std::max(maxCoord, std::ceil(std::abs(p.getX()) + 1.0));
        maxCoord = std::max(maxCoord, std::ceil(std::abs(p.getY()) + 1.0));
    }
    for (const auto& entry : canvas.getRectangles()) {
        const Rectangle& r = entry.second;
        const Point pos = r.getPosition();
        const double xMin = std::abs(pos.getX());
        const double yMin = std::abs(pos.getY());
        const double xMax = std::abs(pos.getX() + r.getWidth());
        const double yMax = std::abs(pos.getY() + r.getHeight());
        maxCoord = std::max(maxCoord, std::ceil(std::max(xMin, xMax) + 1.0));
        maxCoord = std::max(maxCoord, std::ceil(std::max(yMin, yMax) + 1.0));
    }
    return maxCoord;
}

/**
 * 将单个点对象序列化为 JSON 对象字符串。
 * @param id 点的编号。
 * @param point 点对象的常量引用。
 * @return 表示该点的 JSON 字符串。
 */
std::string pointToJson(const std::string& id, const Point& point) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(4);
    out << "{"
        << "\"id\":\"" << escapeJson(id) << "\","
        << "\"type\":\"point\","
        << "\"x\":" << point.getX() << ","
        << "\"y\":" << point.getY()
        << "}";
    return out.str();
}

/**
 * 将单个矩形对象序列化为 JSON 对象字符串，包含位置、宽高、面积和周长。
 * @param id 矩形的编号。
 * @param rectangle 矩形对象的常量引用。
 * @return 表示该矩形完整信息的 JSON 字符串。
 */
std::string rectangleToJson(const std::string& id, const Rectangle& rectangle) {
    const Point pos = rectangle.getPosition();
    std::ostringstream out;
    out << std::fixed << std::setprecision(4);
    out << "{"
        << "\"id\":\"" << escapeJson(id) << "\","
        << "\"type\":\"rectangle\","
        << "\"x\":" << pos.getX() << ","
        << "\"y\":" << pos.getY() << ","
        << "\"width\":" << rectangle.getWidth() << ","
        << "\"height\":" << rectangle.getHeight() << ","
        << "\"area\":" << rectangle.getArea() << ","
        << "\"perimeter\":" << rectangle.getPerimeter()
        << "}";
    return out.str();
}

/**
 * 将当前 Canvas 的完整状态序列化为 JSON 对象字符串。
 * 包含画布名称、图形总数量、点列表、矩形列表、总面积、总周长及视口范围。
 * @param canvas 当前画布对象的常量引用。
 * @return 完整画布状态的 JSON 字符串。
 */
std::string canvasStateToJson(const Canvas& canvas) {
    double totalArea = 0.0;
    double totalPerimeter = 0.0;
    for (const auto& entry : canvas.getRectangles()) {
        totalArea += entry.second.getArea();
        totalPerimeter += entry.second.getPerimeter();
    }

    std::ostringstream out;
    out << std::fixed << std::setprecision(4);
    out << "{"
        << "\"canvasName\":\"" << escapeJson(canvas.getName()) << "\","
        << "\"shapeCount\":" << canvas.getShapeCount() << ","
        << "\"pointCount\":" << canvas.getPoints().size() << ","
        << "\"rectangleCount\":" << canvas.getRectangles().size() << ","
        << "\"totalArea\":" << totalArea << ","
        << "\"totalPerimeter\":" << totalPerimeter << ","
        << "\"viewportLimit\":" << computeViewportLimit(canvas) << ","
        << "\"points\":[";

    const auto& points = canvas.getPoints();
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (i > 0) {
            out << ",";
        }
        out << pointToJson(points[i].first, points[i].second);
    }
    out << "],\"rectangles\":[";

    const auto& rectangles = canvas.getRectangles();
    for (std::size_t i = 0; i < rectangles.size(); ++i) {
        if (i > 0) {
            out << ",";
        }
        out << rectangleToJson(rectangles[i].first, rectangles[i].second);
    }
    out << "]}";
    return out.str();
}

/**
 * 构造统一的 API JSON 响应，包含操作是否成功、提示消息、当前画布状态及可选的目标图形。
 * @param ok 操作是否成功。
 * @param message 面向用户的中文操作结果说明。
 * @param canvas 当前画布对象的常量引用。
 * @param shapeJson 单个相关图形的 JSON 文本（无单个目标图形时传 "null"）。
 * @param status HTTP 状态码，默认为 200。
 * @return 封装完成的 HttpResponse 对象。
 */
HttpResponse makeApiResponse(bool ok, const std::string& message,
                             const Canvas& canvas,
                             const std::string& shapeJson = "null",
                             int status = 200) {
    std::ostringstream out;
    out << "{"
        << "\"ok\":" << (ok ? "true" : "false") << ","
        << "\"message\":\"" << escapeJson(message) << "\","
        << "\"shape\":" << (shapeJson.empty() ? "null" : shapeJson) << ","
        << "\"state\":" << canvasStateToJson(canvas)
        << "}";
    HttpResponse response;
    response.status = status;
    response.contentType = "application/json; charset=utf-8";
    response.body = out.str();
    return response;
}

/**
 * 检查编号是否为空或仅包含空白字符。
 * @param id 待检查的编号字符串。
 * @return 若为空或纯空白则返回 true，否则返回 false。
 */
bool isBlankId(const std::string& id) {
    return id.find_first_not_of(" \t\n\r\f\v") == std::string::npos;
}

/**
 * 检查编号在当前画布中是否已被点或矩形占用。
 * @param canvas 当前画布对象的常量引用。
 * @param id 待检查的编号。
 * @return 若已存在则返回 true，否则返回 false。
 */
bool isIdTaken(const Canvas& canvas, const std::string& id) {
    return canvas.findPoint(id) != nullptr || canvas.findRectangle(id) != nullptr;
}

/**
 * 处理 API 路由请求，调用 src/ 中的 Canvas、Point、Rectangle 完成业务操作。
 * @param request 解析后的 HTTP 请求。
 * @param canvas 服务持有的画布实例引用。
 * @return 包含操作结果与最新画布数据的 HTTP 响应。
 */
HttpResponse handleApiRequest(const HttpRequest& request, Canvas& canvas) {
    const auto params = collectParams(request);

    // 1. 获取当前画布状态与全部图形列表（Lab01 / Lab02 / Lab03 查看画布）
    if (request.method == "GET" && request.path == "/api/state") {
        std::ostringstream msg;
        msg << "画布 \"" << canvas.getName() << "\" 当前共有 "
            << canvas.getShapeCount() << " 个图形（点 "
            << canvas.getPoints().size() << " 个，矩形 "
            << canvas.getRectangles().size() << " 个）。";
        return makeApiResponse(true, msg.str(), canvas);
    }

    // 2. 创建或重置新画布（Lab03 1.(1) 创建并显示画布名称和当前图形数量）
    if (request.method == "POST" && request.path == "/api/canvas") {
        const auto it = params.find("name");
        const std::string name = (it != params.end()) ? trimString(it->second) : "";
        if (name.empty()) {
            return makeApiResponse(false, "创建画布失败：画布名称不能为空。", canvas);
        }
        canvas = Canvas(name);
        std::ostringstream msg;
        msg << "创建画布成功：画布名称=\"" << canvas.getName()
            << "\"，当前图形数量=" << canvas.getShapeCount() << "。";
        return makeApiResponse(true, msg.str(), canvas);
    }

    // 3. 创建并向画布添加独立点（Lab01 1 & Lab03 2.(1)-(2)）
    if (request.method == "POST" && request.path == "/api/points") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "创建点失败：图形编号不能为空。", canvas);
        }
        if (isIdTaken(canvas, id)) {
            return makeApiResponse(
                false, "创建点失败：编号 \"" + id + "\" 已存在于画布中，同一图形不能重复加入。", canvas);
        }
        double x = 0.0;
        double y = 0.0;
        if (!params.count("x") || !params.count("y")
            || !parseFiniteDouble(params.at("x"), x)
            || !parseFiniteDouble(params.at("y"), y)) {
            return makeApiResponse(false, "创建点失败：横坐标和纵坐标必须是有限数值。", canvas);
        }

        Point point(x, y);
        if (!canvas.addPoint(id, point)) {
            return makeApiResponse(false, "创建点失败：参数未通过画布校验。", canvas);
        }
        const Point* saved = canvas.findPoint(id);
        std::ostringstream msg;
        msg << "创建成功：点 " << id << " 位置=(" << formatNumber(x)
            << ", " << formatNumber(y) << ")，画布当前图形数量="
            << canvas.getShapeCount() << "。";
        return makeApiResponse(
            true, msg.str(), canvas,
            saved ? pointToJson(id, *saved) : "null");
    }

    // 4. 创建并向画布添加矩形（Lab01 2 & Lab02 2/3 & Lab03 2.(1)-(2)）
    if (request.method == "POST" && request.path == "/api/rectangles") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "创建矩形失败：图形编号不能为空。", canvas);
        }
        if (isIdTaken(canvas, id)) {
            return makeApiResponse(
                false, "创建矩形失败：编号 \"" + id + "\" 已存在于画布中，同一图形不能重复加入。", canvas);
        }
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        if (!params.count("x") || !params.count("y")
            || !params.count("width") || !params.count("height")
            || !parseFiniteDouble(params.at("x"), x)
            || !parseFiniteDouble(params.at("y"), y)
            || !parseFiniteDouble(params.at("width"), width)
            || !parseFiniteDouble(params.at("height"), height)) {
            return makeApiResponse(
                false, "创建矩形失败：位置坐标、宽度和高度都必须是有限数值。", canvas);
        }

        try {
            Rectangle rectangle(Point(x, y), width, height);
            if (!canvas.addRectangle(id, rectangle)) {
                return makeApiResponse(false, "创建矩形失败：参数未通过画布校验。", canvas);
            }
            const Rectangle* saved = canvas.findRectangle(id);
            std::ostringstream msg;
            msg << "创建成功：矩形 " << id
                << " 位置=(" << formatNumber(x) << ", " << formatNumber(y) << ")"
                << " 宽度=" << formatNumber(width)
                << " 高度=" << formatNumber(height)
                << " 面积=" << formatNumber(rectangle.getArea())
                << " 周长=" << formatNumber(rectangle.getPerimeter())
                << "，画布当前图形数量=" << canvas.getShapeCount() << "。";
            return makeApiResponse(
                true, msg.str(), canvas,
                saved ? rectangleToJson(id, *saved) : "null");
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(
                false, std::string("创建矩形失败：") + error.what() + "。", canvas);
        }
    }

    // 5. 按编号修改独立点坐标（Lab02 1.(1)-(2) 修改图形属性）
    if (request.method == "POST" && request.path == "/api/points/update") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "修改点失败：请输入待修改点的编号。", canvas);
        }
        double x = 0.0;
        double y = 0.0;
        if (!params.count("x") || !params.count("y")
            || !parseFiniteDouble(params.at("x"), x)
            || !parseFiniteDouble(params.at("y"), y)) {
            return makeApiResponse(
                false, "修改点失败：新的横坐标和纵坐标必须是有限数值，原数据保持不变。", canvas);
        }

        try {
            if (!canvas.updatePoint(id, x, y)) {
                return makeApiResponse(
                    false, "修改点失败：画布中未找到编号为 \"" + id + "\" 的点，其他对象保持不变。", canvas);
            }
            const Point* updated = canvas.findPoint(id);
            std::ostringstream msg;
            msg << "修改成功：点 " << id << " 最新位置=("
                << formatNumber(x) << ", " << formatNumber(y) << ")。";
            return makeApiResponse(
                true, msg.str(), canvas,
                updated ? pointToJson(id, *updated) : "null");
        } catch (const std::invalid_argument& error) {
            return makeApiResponse(
                false, std::string("修改点失败：") + error.what() + "，原坐标保持不变。", canvas);
        }
    }

    // 6. 按编号修改矩形位置与尺寸（Lab02 1 & 3 修改图形属性与非法尺寸拦截）
    if (request.method == "POST" && request.path == "/api/rectangles/update") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "修改矩形失败：请输入待修改矩形的编号。", canvas);
        }
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        if (!params.count("x") || !params.count("y")
            || !params.count("width") || !params.count("height")
            || !parseFiniteDouble(params.at("x"), x)
            || !parseFiniteDouble(params.at("y"), y)
            || !parseFiniteDouble(params.at("width"), width)
            || !parseFiniteDouble(params.at("height"), height)) {
            return makeApiResponse(
                false, "修改矩形失败：位置坐标、宽度和高度都必须是有限数值，原尺寸保持不变。", canvas);
        }

        if (canvas.findRectangle(id) == nullptr) {
            return makeApiResponse(
                false, "修改矩形失败：画布中未找到编号为 \"" + id + "\" 的矩形，其他对象保持不变。", canvas);
        }

        try {
            canvas.updateRectangle(id, Point(x, y), width, height);
            const Rectangle* updated = canvas.findRectangle(id);
            std::ostringstream msg;
            msg << "修改成功：矩形 " << id
                << " 最新位置=(" << formatNumber(x) << ", " << formatNumber(y) << ")"
                << " 宽度=" << formatNumber(width)
                << " 高度=" << formatNumber(height)
                << " 面积=" << formatNumber(updated ? updated->getArea() : 0.0)
                << " 周长=" << formatNumber(updated ? updated->getPerimeter() : 0.0) << "。";
            return makeApiResponse(
                true, msg.str(), canvas,
                updated ? rectangleToJson(id, *updated) : "null");
        } catch (const std::invalid_argument& error) {
            const Rectangle* preserved = canvas.findRectangle(id);
            std::ostringstream msg;
            msg << "修改矩形失败：" << error.what() << "；矩形 " << id << " 保持原尺寸";
            if (preserved != nullptr) {
                msg << "（宽度=" << formatNumber(preserved->getWidth())
                    << "，高度=" << formatNumber(preserved->getHeight()) << "）";
            }
            msg << "。";
            return makeApiResponse(
                false, msg.str(), canvas,
                preserved ? rectangleToJson(id, *preserved) : "null");
        }
    }

    // 7. 按编号查找画布中的图形并返回完整信息（Lab02 2 & Lab03 3.(1) & T2）
    if (request.method == "GET" && request.path == "/api/shapes/find") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "查找失败：请输入要查找的图形编号。", canvas);
        }
        if (const Point* point = canvas.findPoint(id)) {
            std::ostringstream msg;
            msg << "查找成功：点 " << id << " 位置=("
                << formatNumber(point->getX()) << ", "
                << formatNumber(point->getY()) << ")。";
            return makeApiResponse(true, msg.str(), canvas, pointToJson(id, *point));
        }
        if (const Rectangle* rectangle = canvas.findRectangle(id)) {
            const Point pos = rectangle->getPosition();
            std::ostringstream msg;
            msg << "查找成功：矩形 " << id
                << " 位置=(" << formatNumber(pos.getX()) << ", " << formatNumber(pos.getY()) << ")"
                << " 宽度=" << formatNumber(rectangle->getWidth())
                << " 高度=" << formatNumber(rectangle->getHeight())
                << " 面积=" << formatNumber(rectangle->getArea())
                << " 周长=" << formatNumber(rectangle->getPerimeter()) << "。";
            return makeApiResponse(
                true, msg.str(), canvas, rectangleToJson(id, *rectangle));
        }
        return makeApiResponse(
            false, "查找失败：画布中不存在编号为 \"" + id + "\" 的图形。", canvas);
    }

    // 8. 按编号从画布删除指定图形（Lab03 2.(1)-(2) & T3）
    if (request.method == "POST" && request.path == "/api/shapes/delete") {
        const std::string id = params.count("id") ? trimString(params.at("id")) : "";
        if (isBlankId(id)) {
            return makeApiResponse(false, "删除失败：请输入要删除的图形编号。", canvas);
        }
        if (!canvas.removeShape(id)) {
            std::ostringstream msg;
            msg << "删除失败：画布中不存在编号为 \"" << id
                << "\" 的图形，画布当前图形数量仍为 " << canvas.getShapeCount() << "。";
            return makeApiResponse(false, msg.str(), canvas);
        }
        std::ostringstream msg;
        msg << "删除成功：已从画布移除图形 \"" << id
            << "\"，画布当前图形数量=" << canvas.getShapeCount() << "。";
        return makeApiResponse(true, msg.str(), canvas);
    }

    return makeApiResponse(false, "未找到对应的 API 接口：" + request.path, canvas, "null", 404);
}

/**
 * 根据文件扩展名返回对应的 HTTP Content-Type。
 * @param path 文件路径。
 * @return MIME 类型字符串。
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
 * 自动定位 lab_3/web 前端静态资源目录，支持从工程根目录、build 目录或 lab_3 目录启动。
 * @return 定位到的 web 目录路径。
 */
std::filesystem::path locateWebDirectory() {
    const std::filesystem::path sourceDir =
        std::filesystem::path(__FILE__).parent_path();
    const std::vector<std::filesystem::path> candidates = {
        sourceDir / "../web",
        std::filesystem::current_path() / "lab_3/web",
        std::filesystem::current_path() / "web",
        std::filesystem::current_path() / "../lab_3/web"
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
 * 读取并返回 web 目录下的静态网页文件（HTML / CSS / JS）。
 * @param webDir 前端静态资源根目录。
 * @param requestPath 请求的 URL 路径。
 * @return 包含静态文件内容的 HTTP 响应；文件不存在时返回 404。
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
 * 从客户端套接字读取完整的 HTTP 请求（包含请求头与 Content-Length 指定长度的请求体）。
 * @param clientSocket 客户端连接套接字。
 * @param request 接收解析结果的 HttpRequest 引用。
 * @return 读取并解析成功返回 true，连接关闭或报文格式错误返回 false。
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
 * 将 HttpResponse 序列化为标准 HTTP/1.1 报文并写入客户端套接字。
 * @param clientSocket 客户端连接套接字。
 * @param response 待发送的响应对象。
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
 * 启动 TinyCanvas Lab03 本地 Web 服务，将前端网页操作映射至 Canvas 数据结构。
 * 支持命令行参数指定端口号（默认 8080）。
 * @param argc 命令行参数数量。
 * @param argv 命令行参数数组。
 * @return 正常退出返回 0，套接字启动失败返回非 0。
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
                  << "，请检查端口是否被占用或传入其他端口号（如 ./server 8081）。\n";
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

    Canvas canvas("TinyCanvas-Lab03");
    const std::filesystem::path webDir = locateWebDirectory();

    std::cout << "========================================================\n"
              << "  TinyCanvas Lab03 中间服务已启动\n"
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
                response = handleApiRequest(request, canvas);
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
