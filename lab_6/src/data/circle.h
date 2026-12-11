#ifndef TINYCANVAS_CIRCLE_H_
#define TINYCANVAS_CIRCLE_H_

#include "../shape.h"

// 该功能为 lab4 实现。
/** 圆
 * 编号和圆心由 Shape 维护。
 */
class Circle : public Shape {
public:
    Circle(const std::string& id, Point center, double radius)
        : Shape(id, center), radius_(radius) {
        validateRadius(radius);
    }
    std::string getType() const override { return "circle"; }
    double getRadius() const { return radius_; }
    double getArea() const override { return std::acos(-1.0) * radius_ * radius_; }
    double getPerimeter() const override { return 2 * std::acos(-1.0) * radius_; }

    /** 校验后更新半径；失败时保留原半径。 */
    void setRadius(double radius) {
        validateRadius(radius);
        radius_ = radius;
    }
    // 该功能为 lab_6 实现。
    /**
     * 保持圆心不变，按 FACTOR 缩放半径。
     * @param factor 有限正比例。
     * @throws std::invalid_argument 比例或新参数非法；原对象不变。
     */
    void scale(double factor) override {
        if (!std::isfinite(factor) || factor <= 0) {
            throw std::invalid_argument("缩放比例必须是有限正数");
        }
        setRadius(getRadius() * factor);
    }

    void show(std::ostream& output) const override {
        const Point p = getPosition();
        output << "circle " << getId() << " 圆心=(" << p.getX()
               << ',' << p.getY() << ") 半径=" << radius_
               << " 面积=" << getArea() << " 周长=" << getPerimeter();
    }

private:
    static void validateRadius(double radius) {
        if (!std::isfinite(radius) || radius <= 0) {
            throw std::invalid_argument("圆的半径必须是有限正数");
        }
    }
    double radius_;
};

#endif
