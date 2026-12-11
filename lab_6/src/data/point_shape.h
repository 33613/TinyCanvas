#ifndef TINYCANVAS_POINT_SHAPE_H_
#define TINYCANVAS_POINT_SHAPE_H_

#include "../shape.h"

// 该功能为 lab4 实现。
/** 
 * 为独立点提供图形接口；Point 本身继续作为坐标值类型。 
 */
class PointShape : public Shape {
public:
    PointShape(const std::string& id, Point position) : Shape(id, position) {}
    std::string getType() const override { return "point"; }
    /** 约定独立点的面积为零。 */
    double getArea() const override { return 0; }
    /** 约定独立点的周长为零。 */
    double getPerimeter() const override { return 0; }
    // 该功能为 lab_6 实现。
    /**
     * 保持独立点的位置不变，面积和周长继续为零。
     * @param factor 有限正比例。
     * @throws std::invalid_argument 比例或新参数非法；原对象不变。
     */
    void scale(double factor) override {
        if (!std::isfinite(factor) || factor <= 0) {
            throw std::invalid_argument("缩放比例必须是有限正数");
        }
    }

    // 该功能为 lab_5 实现。
    /** 显示独立点的完整属性，面积和周长沿用零的约定。 */
    void show(std::ostream& output) const override {
        const Point p = getPosition();
        output << "point " << getId() << " 位置=(" << p.getX()
               << ',' << p.getY() << ')'
               << " 面积=" << getArea() << " 周长=" << getPerimeter();
    }
};

#endif
