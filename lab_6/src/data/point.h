#ifndef TINYCANVAS_POINT_H_
#define TINYCANVAS_POINT_H_

#include <cmath>
#include <stdexcept>

/**
 * 二维坐标点
 */
class Point {
public:
    /** 使用有限坐标构造点；非法坐标抛出 std::invalid_argument。 */
    Point(double x, double y) : x_(x), y_(y) {
        validate(x, y);
    }

    /** 返回横坐标，不修改对象。 */
    double getX() const { return x_; }
    /** 返回纵坐标，不修改对象。 */
    double getY() const { return y_; }

    /** 同时更新坐标；校验失败时原坐标不变。 */
    void setPosition(double x, double y) {
        validate(x, y);
        x_ = x;
        y_ = y;
    }

private:
    static void validate(double x, double y) {
        if (!std::isfinite(x) || !std::isfinite(y)) {
            throw std::invalid_argument("点的坐标必须是有限数值");
        }
    }

    double x_;
    double y_;
};

#endif
